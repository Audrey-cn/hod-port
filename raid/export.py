"""Compile local chapter boss OPD and JNT2 into single-sheet clips and C++ data."""
from pathlib import Path
import os,sys,struct
from math import sin,cos,pi
from PIL import Image

ROOT=Path(__file__).resolve().parents[1]
sys.path[:0]=[str(ROOT),str(ROOT/'actors'),str(ROOT/'core'),str(ROOT/'cast')]
from fauna import Local,read_rig,pose
from ambient_data import parameters,rectangles
from export_more import enemy_page
from export_actors import frames,section,sequences,mirror,check,combine,asset,label
from check_atlas import verify_atlas

KEYS=['','puppet','last','brau','death','x1dr00','asyu','DLL_Region','DLL_PsBeel',
      'DLL_FcDracula','DLL_Ryukotsu','x1dr01','DRA3']
STAGES=(0,1,2,5,7,8,4,3,9,10,11)
EMPTY=(0,0,0,0)

def sources(data,dlc):
    files=[None]+[data/'opd'/f for f in (
        'boss/puppet/p_puppet.opd','enemy/last/p_last.opd','enemy/brau/p_brau00.opd',
        'boss/death/p_death.opd','boss/X1DR00/P_X1DR00.OPD','boss/asyu/p_asyu.opd')]
    for f in ('DLL_region/p_region.opd','DLL_PsBeel/P_BEL.OPD',
              'DLL_FcDracula/p_FCdracula.opd','DLL_ryukotsu/p_ryukotsu.opd'):
        file,=dlc.glob('*stagepack*/data/enemy/'+f)
        files.append(file)
    return files+[data/'opd/boss/X1DR01/P_X1DR01.OPD',data/'opd/boss/DRA3/P_DRA3.OPD']

def stats(data,dlc):
    result=parameters(data)
    for f in sorted(dlc.glob('*stagepack*/data/enemy/EnemyParam*.dat')):
        raw=f.read_bytes()
        magic,v,n=struct.unpack_from('>4sII',raw)
        check((magic,v,n*96+12)==(b'ENEM',1,len(raw)),'enemy records')
        for i in range(n):
            row=raw[12+i*96:108+i*96]
            name=row[80:].split(b'\0')[0].decode('ascii')
            check(name not in result,'duplicate enemy')
            result[name]=struct.unpack_from('>I4xI',row,4)
    return result

def spawn(data,dlc,stage):
    name='stage00_%02d_set.dat'%STAGES[stage]
    paths=[p/'stage'/name for p in [data,*dlc.glob('*stagepack*/data')]]
    path,=[p for p in paths if p.exists()]
    blob=path.read_bytes()
    _,_,off,_,_,_,_,n=struct.unpack_from('>5I3H',blob,4)
    check(blob[:4]==b'SSD*' and 30<=off<=len(blob)-32*n,'stage entries')
    rows=[blob[off+32*i:off+32*(i+1)] for i in range(n)]
    row,=[r for r in rows if r[8:].split(b'\0')[0].decode('ascii')==KEYS[stage]]
    packed,y=struct.unpack_from('>hH',row,4)
    check(y<8192 and packed>=0,'invalid boss spawn')
    return packed>>1,y,1 if packed&1 else -1

class Brau(Local):
    """Skip unknown flip 8 only in unused OPD poses, never render one."""
    def __init__(self,path):
        b=path.read_bytes()
        check(b[:2]==b'\x03t' and struct.unpack_from('>I',b,32)[0]==len(b),'brau OPD')
        self.col=asset(path.parent,label(section(b,0x2c),5),'col')
        table=section(b,0x34)
        cnt,stride=struct.unpack_from('>HB',table)
        check(stride==38 and len(table)==16+cnt*stride,'page table')
        self.pages=[enemy_page(asset(path.parent,label(table,16+i*stride),'csr')) for i in range(cnt)]
        body=bytearray(section(b,0x3c))
        n,h,l,r=struct.unpack_from('>HBBB',body)
        p=16
        self.excluded=set()
        for i in range(n):
            boxes,m=struct.unpack_from('>HH',body,p+39)
            p+=h+l*boxes
            for j in range(m):
                if body[p+15]==8:
                    self.excluded.add(i)
                    body[p+15]=0
                p+=r
        self.frames=frames(body)
        self.sequences=sequences(section(b,0x44))
    def render(self,k):
        check(k not in self.excluded,'extended brau frame')
        return super().render(k)

def move(sprite,dx,dy):
    x,y,im=sprite
    return x+dx,y+dy,im

def shift(rect,dx,dy):
    x,y,w,h=rect
    return (x+dx,y+dy,w,h) if w else EMPTY

def horizontal(rect):
    x,y,w,h=rect
    return (-x-w,y,w,h) if w else EMPTY

def extent(sprite):
    x,y,im=sprite
    left,top,right,bottom=im.getchannel('A').getbbox()
    return x+left,y+top,right-left,bottom-top

def visible(sprite):
    x,y,w,h=extent(sprite)
    return (x+w//4,y+h//6,max(1,w//2),max(1,h*2//3))

def at(seq,t):
    for frame,d in seq:
        if t<d:return frame
        t-=d
    return seq[-1][0]

def anim(a,seq):
    return [(k,d) for k,d in a.sequences[seq] if d]

def union_timeline(first,second):
    points={0}
    for seq in (first,second):
        end=0
        for _,d in seq:
            end+=d
            points.add(end)
    edges=sorted(points)
    for t,u in zip(edges,edges[1:]):
        yield at(first,t),at(second,t),u-t

def generic(idx,a,boxes,mode):
    # Source bodies are left-facing. Reuse original frame durations and
    # emit a separate attack window only on the relevant contact keys.
    choices={
        3:(0,21,22),4:(10,21,13),5:(13,0,2),6:(12,42,50),
        10:(6,9,10),11:(0,1,3)
    }
    clip=choices[idx][mode]
    for j,(k,d) in enumerate(anim(a,clip)):
        pic=a.render(k)
        if idx==6:
            veil,dt=anim(a,clip+1)[j]
            check(dt==d,'mismatched scarf layer')
            pic=combine([a.render(veil),pic])
        r=boxes[k]
        hurt=r[0] if r else visible(pic)
        hit=EMPTY
        if mode:
            if idx in (6,10) and len(r)>1:
                hit=r[1]
            elif idx==4 and len(r)>2 and (mode==2 or j>=2):
                hit=r[2]
            elif idx==11 and j in ((5,6,7,8) if mode==1 else (3,4)):
                hit=r[0]
            elif idx==5 and j in ((5,6) if mode==1 else (3,4)):
                hit=r[1]
            elif idx==3 and j in ((5,6) if mode==1 else (6,7)):
                hit=r[0]
            elif idx==10 and mode==2 and 8<=j<=14:
                hit=r[0]
        secondary=r[3] if idx==11 and len(r)>3 else EMPTY
        yield d,pic,hurt,hit,secondary

def puppet(a,boxes,mode):
    face=anim(a,3 if mode else 2)
    hand=anim(a,6 if mode==1 else 4)
    for k,j,d in union_timeline(face,hand):
        # Original arm and hand frames have wrist pivots. Each side attaches
        # to the same mask, with a separate captive on the grabbing motion.
        wrist=move(a.render(j),-55,17)
        other=mirror(move(a.render(9),-55,17))
        parts=[move(a.render(8),-55,-35),mirror(move(a.render(8),-55,-35)),
               wrist,other,a.render(k)]
        hit=EMPTY
        if mode==1 and boxes[j] and j>=15:hit=shift(boxes[j][0],-55,17)
        if mode==2 and k>=5:hit=boxes[k][0]
        yield d,combine(parts),boxes[k][0],hit

def region(a,boxes,mode):
    if not mode:
        yield 84,a.render(125),boxes[60][0],EMPTY,boxes[78][0]
        return
    # The exposed core and its eight OPD limbs use a common 12-key clock.
    limbs=[anim(a,k) for k in (1,2,3,4,7,8,9,10)]
    for j,(_,d) in enumerate(limbs[0]):
        parts=[]
        for seq in limbs:
            k,dt=seq[j]
            check(dt==d,'legion limbs')
            pic=a.render(k)
            x,y,w,h=extent(pic)
            parts.append(move(pic,round((x+w/2)*.85),round((y+h/2)*.85)))
        box=visible(parts[6 if mode==1 else 0]) if 3<=j<9 else EMPTY
        yield d,combine(parts+[a.render(0)]),boxes[0][0],box

def beel(a,boxes,mode):
    # Body frame 35 contains the precise placements of head and torso
    # sprites. Keep the original layer order and swap only these parts.
    base=a.frames[35]
    check(len(base)==13,'beel parts')
    def replace(k,j):
        parts=base[:4]
        for f,dx,dy in [(k,-20,21),(j,-32,40)]:
            parts=parts+[(x+dx,y+dy,*rest) for x,y,*rest in a.frames[f]]
        a.frames.append(parts+base[8:])
        return a.render(len(a.frames)-1)
    for j,(k,d) in enumerate(anim(a,(0,1,2)[mode])):
        pic=replace(k if mode==0 else 1,k if mode==1 else 2)
        hurt=shift(boxes[2][0],-32,40)
        hit=EMPTY
        if mode==1 and j in (1,2):hit=shift(boxes[k][1],-32,40)
        if mode==2:
            fly=move(a.render(k),-162,80)
            pic=combine([pic,fly])
            if j>0:hit=shift(boxes[k][0],-162,80)
        # The assembled torso holds the same lower leg as pose 11.
        origin=a.frames[11][0]
        attached,=[r for r in base if r[2:]==origin[2:]]
        leg=shift(boxes[11][0],attached[0]-origin[0],attached[1]-origin[1])
        yield d,pic,hurt,hit,leg

def origins(a,boxes,mode,form):
    if form:
        for k,d in anim(a,(5,9,11,6,7,8,10)[mode]):
            yield d,a.render(k),boxes[k][0],boxes[k][1] if mode else EMPTY
    else:
        for k,d in anim(a,(2,3,3)[mode]):
            # OPD 4 now belongs to the emitted object. Do not bake a
            # stationary duplicate into the firing pose or its contact box.
            pic=combine([a.render(k),move(a.render(0),0,-39)])
            yield d,pic,shift(boxes[0][0],0,-39),EMPTY

def third(a,boxes,mode):
    # Full composite references include all heads and both arms. Animate
    # the left hand and preserve the texture coordinates of the other parts.
    for j,(k,d) in enumerate(anim(a,4 if mode else 3)):
        base=a.frames[55 if mode==2 else 53]
        part=next(i for i,r in enumerate(base) if r[2:7]==(0,0,0,64,88) and r[-1]==0)
        x,y=base[part][:2]
        dx,dy=x-a.frames[7][0][0],y-a.frames[7][0][1]
        replacement=[(u+dx,v+dy,*rest) for u,v,*rest in a.frames[k]]
        a.frames.append(base[:part]+replacement+base[part+1:])
        pic=a.render(len(a.frames)-1)
        yield d,pic,boxes[22][0],shift(boxes[k][0],dx,dy) if mode and j in (3,4) else EMPTY

def giant(a,path,mode):
    file,=path.parent.glob('*.jnt2')
    rig=read_rig(path,file,a)
    joints,poses,order,_,clips=rig
    for _,row in poses:
        for i,(parent,frame,flags,_) in enumerate(joints):
            if flags&4:
                row[i]=(row[parent][0],*row[i][1:])
    blob=file.read_bytes()
    n,_,shown,m,p=struct.unpack_from('>5B',blob,38)
    check((n,shown,m,p)==(39,27,16,123),'last rig')
    off=48+n*4+(2+n*4)*p
    contacts=[struct.unpack_from('>h6B',blob,off+8*i) for i in range(m)]
    seq=clips[(0,21,6)[mode]]
    for j,(idx,d,ease) in enumerate(seq):
        nxt=seq[(j+1)%len(seq)][0]
        for tick in range(0,d,25):
            u=tick/d
            t=(u,u*u,u*(2-u),u*u*(3-2*u))[ease]
            pic=pose(a,rig,idx,nxt,t,None)
            (ax,ay),first=poses[idx]
            (bx,by),last=poses[nxt]
            pivots=[]
            for i,(parent,_,flag,_) in enumerate(joints):
                theta,l,_=first[i]
                other,c,_=last[i]
                angle=(theta+t*((other-theta+32768)%65536-32768))*pi/32768
                x,y=ax+t*(bx-ax),ay+t*(by-ay)
                if i:
                    x,y,phi=pivots[parent]
                    angle0=phi+(flag&3)*pi/2
                    length=l+t*(c-l)
                    x+=cos(angle0)*length
                    y+=sin(angle0)*length
                pivots.append((x,y,angle))
            boxes=[]
            for theta,dist,w,h,bone,mask,pad in contacts:
                x,y,phi=pivots[bone]
                phi+=theta*pi/32768
                boxes.append((round(x+dist*cos(phi)-w/2),round(y+dist*sin(phi)-h/2),w,h))
            hit=EMPTY
            if mode and j==1:
                hit=min((boxes[2],boxes[3],boxes[9]),key=lambda box:box[0])
            # Select the load-bearing foot contact, keeping its exact native
            # extents. The front foot may change during the sweep.
            foot=max((boxes[k] for k in (10,11,13,14)),key=lambda r:r[1]+r[3])
            yield min(25,d-tick),pic,boxes[8],hit,foot

def compile_form(idx,path,form):
    actor=(Brau if idx==3 else Local)(path)
    boxes=rectangles(section(path.read_bytes(),0x3c))
    for mode in range(7 if idx==9 and form else 3):
        if idx==2:
            clip=giant(actor,path,mode)
        elif idx==9:
            clip=origins(actor,boxes,mode,form)
        elif idx in (1,7,8,12):
            clip={1:puppet,7:region,8:beel,12:third}[idx](actor,boxes,mode)
        else:
            clip=generic(idx,actor,boxes,mode)
        result=[]
        for d,pic,hurt,hit,*extra in clip:
            x,y,w,h=extent(pic)
            if not result:
                # Airborne forms retain a common pivot across all modes.
                if mode==0:base=(x+w//2,y+h)
                center,sole=base
            if idx==2:sole=y+h
            if idx in (3,6,9,10):sole=0
            offset=(-center,-sole)
            image=mirror(move(pic,*offset))
            body=horizontal(shift(hurt,*offset))
            attack=horizontal(shift(hit,*offset))
            check(d>0 and body[2]>0 and body[3]>0,'empty contact')
            secondary=horizontal(shift(extra[0],*offset)) if extra else EMPTY
            ox,oy,img=image
            for left,top,width,height in (body,attack,secondary):
                if width:
                    check(img.getchannel('A').crop((left-ox,top-oy,left+width-ox,top+height-oy)).getbbox(),
                          'invisible contact '+str((idx,mode,len(result),left,top,width,height)))
            result.append((d,image,body,attack,secondary))
        check(result and any(bool(r[3][2]) for r in result)==bool(mode and (idx!=9 or form)),'bad clip '+str((idx,mode)))
        yield result

def pack(dest,name,actions):
    # Pack the larger OPD bodies in width-limited rows with a transparent
    # border. Duplicate sprites reuse a single atlas rectangle.
    coords={}
    rows=[]
    placements=[]
    x=y=1
    row=0
    for action,values in sorted(actions.items()):
        for dt,(dx,dy,sprite) in values:
            bounds=sprite.getchannel('A').getbbox()
            check(bounds is not None,'blank boss')
            sprite=sprite.crop(bounds)
            w,h=sprite.size
            token=(w,h,sprite.tobytes())
            if token not in coords:
                if x+w+1>2048:
                    x,y,row=1,y+row+2,0
                coords[token]=(x,y,w,h)
                placements.append((x,y,sprite))
                x+=w+2
                row=max(row,h)
            rows.append((action,dt,*coords[token],dx+bounds[0],dy+bounds[1]))
    width=max(x+s.width+1 for x,y,s in placements)
    height=y+row+1
    check(max(width,height)<=4096,'boss atlas too large')
    atlas=Image.new('RGBA',(width,height))
    for x,y,sprite in placements:atlas.paste(sprite,(x,y))
    atlas.save(dest/(name+'.png'))
    (dest/(name+'.txt')).write_text(''.join(' '.join(map(str,row))+'\n' for row in rows),encoding='ascii')
    verify_atlas(dest,name,actions)
    print(name,width,height,'motions',len(actions),'keys',len(rows),'unique',len(placements),flush=True)

def row(*v):
    return '{'+','.join(map(str,v))+'}'


def region_parts(path,actions):
    # The intact OPD 125 shell consists of exactly these 9 disjoint sets of
    # frame references. Verify both placement and ordering against the source.
    actor=Local(path)
    boxes=rectangles(section(path.read_bytes(),0x3c))
    shell=(78,75,71,68,64,89,85,82,60)
    order=(5,3,4,7,1,0,6,2,8)
    combined=actor.frames[125]
    count=0
    for index in order:
        original=actor.frames[shell[index]]
        members=combined[count:count+len(original)]
        check(members==original or members==list(reversed(original)), 'region shell pieces')
        count+=len(members)
    check(count==len(combined),'region shell coverage')
    # Keep these in the existing single sheet. The additional tracks map
    # directly to source frame numbers and are sampled by the arm driver.
    for key in [0,*range(8,15),57,58,59,*shell,*range(92,112),114,118,125]:
        actions[1000+key]=[(1,actor.render(key))]
    return [row(*boxes[k][0]) for k in (*shell,0)]

def export(data,dest,dlc):
    dest.mkdir(mode=0o700,parents=True,exist_ok=True)
    files=sources(data,dlc)
    entries=stats(data,dlc)
    bosses,phases,clips,steps,extras,poses=[],[],[],[],[],[]
    for stage in range(1,11):
        ids={5:[5,11,12],9:[9,9]}.get(stage,[stage])
        x,y,dir=spawn(data,dlc,stage)
        hp=sum(entries[KEYS[i]][0] for i in set(ids))
        name='raid'+str(stage)
        bosses.append(row('"'+KEYS[stage]+'"','"'+name+'"',x,y,hp,entries[KEYS[stage]][1],len(ids),dir))
        actions={}
        for form,idx in enumerate(ids):
            phases.append(row(*entries[KEYS[idx]]))
            for mode,values in enumerate(compile_form(idx,files[idx],form)):
                first=len(steps)
                time=0
                event=-1
                actions[3*form+mode]=[(t,s) for t,s,*_ in values]
                for d,_,hurt,hit,extra in values:
                    if event<0 and hit[2]:event=time
                    time+=d
                    steps.append(row(time,row(*hurt),row(*hit)))
                    extras.append(row(*extra))
                (clips if mode<3 else poses).append(row(first,len(values),time,event))
        if stage==7:shell=region_parts(files[stage],actions)
        if stage==10:
            ryu=[]
            source=Local(files[stage])
            boxes=rectangles(section(files[stage].read_bytes(),0x3c))
            for pose in range(14):
                values=actions[100+pose]=[]
                first=len(steps)
                age=0
                trigger=-1
                for k,d in anim(source,pose):
                    values.append((d,mirror(source.render(k))))
                    collision=boxes[k]
                    hurt=horizontal(collision[0]) if collision else EMPTY
                    hit=horizontal(collision[1]) if len(collision)>1 else EMPTY
                    if hit[2] and trigger<0:trigger=age
                    age+=d
                    steps.append(row(age,row(*hurt),row(*hit)))
                    extras.append(row(*EMPTY))
                ryu.append(row(first,len(values),age,trigger))
        pack(dest,name,actions)
    tables=[]
    for typ,key,items in [('Boss','bosses',bosses),('Phase','phases',phases),('Clip','clips',clips),('Clip','originsPoses',poses),('Step','steps',steps),('Box','secondary',extras),('Box','regionShell',shell),('Clip','ryuClips',ryu)]:
        tables.append('inline constexpr '+typ+' '+key+'[]={\n'+',\n'.join(items)+'\n};\n')
    (dest.parent/'raid.inc').write_text(''.join(tables),encoding='ascii')
    print('bosses',len(bosses),'forms',len(phases),'actions',len(clips)+len(poses),'frames',len(steps))

if __name__=='__main__':
    os.umask(0o077)
    if len(sys.argv)!=4:raise SystemExit('usage: raid/export.py data assets DLC')
    export(*map(Path,sys.argv[1:]))
