"""Compile additional sprite-based enemies from the shared OPD library."""
import json,sys,struct,re
from pathlib import Path
root=Path(__file__).resolve().parents[1]
sys.path[:0]=[str(root),str(root/'actors')]
from export_more import Enemy, SOURCES
from export_actors import check,write,mirror
from ambient_data import parameters
from combat import Common
from functools import lru_cache

class Local(Enemy):
    def __init__(self, source):
        super().__init__(source)
        # The succ COL declares mode 6 but stores 5-bit BGR channels already
        # shifted into bits 3..7. Confirm the entire table before unpacking.
        if source.stem.lower()=='p_succ' and self.col[8]==6:
            raw=self.col[32:]
            check(len(raw)==16384 and max(raw)>63 and not any(raw[3::4]) and
                  all(v%8==0 for v in raw),'unknown succ COL layout')
            self.col=self.col[:8]+bytes([5])+self.col[9:32]+bytes(v>>3 for v in raw)

    @lru_cache(None)
    def page(self,i,bank):
        if self.col[8]==6 and max(self.col[32:])>31:return Common.page(self,i,bank)
        return super().page(i,bank)

aliases={'DLL_FCaltair':'DLL_FCnomi','frdm':'frdm00','sedm':'sedm00','thdm':'thdm00','DLL_FuHbsr':'DLL_hibashira',
 'DLL_FuSimon':'DLL_sklsimon','DLL_FuFugubara':'DLL_fuguba','DLL_FuHiguruma':'DLL_higuru',
 'DLL_FClance':'DLL_FCarmor','DLL_FCaxe':'DLL_FCarmor','DLL_FCredskl':'DLL_FCskl','DLL_FcGuillotine':'DLL_FCgilo'}
air=set('sedm thdm DLL_FCaltair DLL_FCdeath DLL_FCmedusa medusa imp harpy sakyu evil majo fu_he fu_sg spec00 frdm DLL_FCbat DLL_FCghost DLL_FCcrow DLL_FCmeduhead DLL_FCbigbat DLL_FuHisyouka DLL_FuKetsugan DLL_FuHannya DLL_PSgaibon'.split())
# Do not mistake a boss component or a disassembled set of joints for a full actor.
special=set('last brau puppet death x1dr00 asyu DLL_Region DLL_PsBeel DLL_FcDracula DLL_Ryukotsu DLL_FcDraPet'.split())
# Verified against the local bestiary. The first OPD clip may describe
# a projectile, a sleeping pose or a different enemy sharing the sheet.
motion={
    'DLL_FCaltair':3, 'DLL_FCaxe':1, 'DLL_FCbat':1, 'DLL_FCbigbat':1,
    'DLL_FCcrow':1, 'DLL_FCfranc':1, 'DLL_FCmedusa':1, 'DLL_FCmummy':1,
    'DLL_FCpanther':2, 'DLL_FCredskl':3, 'DLL_FCwhitedra':1,
    'DLL_FuDokugan':3, 'DLL_FuRyukibi':5,
    'buer':3, 'frank':1, 'grasha':10, 'mum':1, 'pros':1,
    'sakyu':1, 'sf_une':1, 'snip0':1, 'wdrag':1,
}

from math import sin,cos,pi,ceil,hypot
from PIL import Image
from export_actors import asset,label,section,frames as read_frames,texture,combine

# This earlier OPD revision carries a valid frame table but no animation block.
# All motion is supplied by the companion JNT2.
class Guard(Local):
    def __init__(self,file):
        blob=file.read_bytes()
        check(blob[:8]==b'\0\x04061020' and struct.unpack_from('>I',blob,32)[0]+32==len(blob),
              'unexpected guard OPD')
        self.col=asset(file.parent,label(section(blob,0x2c),5),'col')
        table=section(blob,0x34)
        check(len(table)==92 and struct.unpack_from('>HB',table)==(2,38),'guard page table')
        self.pages=[texture(asset(file.parent,label(table,16+i*38),'csr')) for i in range(2)]
        self.frames=read_frames(section(blob,0x3c))
        check(len(self.frames)==21,'guard frames')
        self.sequences=[]

rig_motion={'ent':1,'dula00':0,'frdm':1,'sedm':1,'thdm':1,'final':15}

def read_rig(source,file,a):
    data=file.read_bytes()
    check(len(data)>=48 and data[:2]==b'\x01#' and label(data,2).lower()==source.name.lower(),'wrong rig')
    n,hidden,shown,contacts,num,extra,nseq=struct.unpack_from('>7B',data,38)
    check(n==hidden+shown and num and nseq,'rig shape')
    pos=48
    def read(fmt):
        nonlocal pos
        check(pos+struct.calcsize(fmt)<=len(data),'truncated rig')
        row=struct.unpack_from(fmt,data,pos)
        pos+=struct.calcsize(fmt)
        return row
    joints=[read('>4B') for _ in range(n)]
    for i,(parent,frame,flag,pad) in enumerate(joints):
        check((parent<i if i else parent==255) and flag<8 and pad==0,'joint topology')
        check(frame==255 or frame<len(a.frames),'joint sprite index')
    poses=[(read('>bb'),[read('>hBB') for _ in joints]) for _ in range(num)]
    check(all(f==255 or f<len(a.frames) for _,p in poses for _,_,f in p),'bad pose')
    pos+=8*contacts
    mounts=[read('>hBB') for _ in range(extra)]
    check(all(i<n for _,_,i in mounts),'mount index')
    order=read('>'+str(shown)+'B')
    check(sorted(order)==[i for i,j in enumerate(joints) if j[1]!=255],'draw order')
    seq=[[read('>3B') for _ in range(read('B')[0])] for _ in range(nseq)]
    check(pos==len(data) and all(k<num and d and ease<4 for s in seq for k,d,ease in s),'bad clip')
    return joints,poses,order,mounts,seq

def pose(a,rig,ia,ib,t,attachment):
    joints,poses,order,mounts,_=rig
    (ax,ay),first=poses[ia]
    (bx,by),last=poses[ib]
    pivots=[]
    parts=[]
    for i,(parent,frame,flag,pad) in enumerate(joints):
        theta,l,f=first[i]
        other,c,_=last[i]
        # OPD sprites use absolute angles. The parent's axis determines the
        # offset only. Hidden joints must still retain their own rotation.
        angle=(theta+t*((other-theta+32768)%65536-32768))*pi/32768
        px,py=ax+t*(bx-ax),ay+t*(by-ay)
        if i:
            x,y,ang,_=pivots[parent]
            direction=ang+(flag&3)*pi/2
            length=l+t*(c-l)
            px,py=x+cos(direction)*length,y+sin(direction)*length
        pivots.append((px,py,angle,frame if f==255 else f))
    for i in order:
        px,py,angle,k=pivots[i]
        dx,dy,s=a.render(k)
        radius=ceil(hypot(max(abs(dx),abs(dx+s.width)),max(abs(dy),abs(dy+s.height))))+1
        check(radius<512,'rig extent')
        c=cos(angle)
        q=sin(angle)
        inverse=(c,q,-radius*(c+q)-dx,-q,c,radius*(q-c)-dy)
        tile=s.transform((2*radius,2*radius),Image.Transform.AFFINE,inverse,resample=Image.Resampling.NEAREST)
        bbox=tile.getbbox()
        if bbox:
            parts.append((round(px)-radius+bbox[0],round(py)-radius+bbox[1],tile.crop(bbox)))
    if attachment is not None:
        # The additional JNT2 records between collision boxes and the draw
        # order anchor the wings (joint 1) and loose head (joint 15).
        alpha,distance,i=mounts[-1]
        check(i==(15 if len(mounts)==10 else 1),'attachment joint')
        x,y,angle,_=pivots[i]
        angle+=alpha*pi/32768
        dx,dy,s=a.render(attachment)
        item=(round(x+distance*cos(angle))+dx,round(y+distance*sin(angle))+dy,s)
        parts.insert(0 if i==1 else len(parts),item)
    return combine(parts)

def articulated(key,source,file):
    a=(Guard if key=='final' else Local)(source)
    rig=read_rig(source,file,a)
    seq=rig[-1][rig_motion[key]]
    wings=key in ('frdm','sedm','thdm')
    if wings:
        layers=[k for k,d in a.sequences[0] for _ in range(d)]
        check(len(layers)==sum(v[1] for v in seq),'wing timeline')
    output=[]
    clock=0
    for i,(idx,duration,ease) in enumerate(seq):
        nxt=seq[(i+1)%len(seq)][0]
        for time in range(0,duration,5):
            length=min(5,duration-time)
            u=time/duration
            check(ease<=2,'unknown easing')
            t=(u,u*u,u*(2-u))[ease]
            attachment=layers[clock] if wings else (a.sequences[0][0][0] if key=='dula00' else None)
            pic=pose(a,rig,idx,nxt,t,attachment)
            if not wings:
                x,_,img=pic
                pic=(x,-img.height,img)
            check(pic[2].width>=45 and pic[2].height>=60,'partial rig')
            output.append((length,mirror(pic)))
            clock+=length
    return output


def bundle(data,out,dlc):
    sys.path.insert(0,str(root/'cast'))
    from check_atlas import verify_atlas
    stats=parameters(data)
    dirs={p.name.lower():p for p in (data/'opd/enemy').iterdir() if p.is_dir()}
    for param in sorted(dlc.glob('*stage*/data/enemy/EnemyParam*.dat')):
        d=param.read_bytes()
        magic,v,n=struct.unpack_from('>4sII',d)
        check((magic,v,n*96+12)==(b'ENEM',1,len(d)),'enemy records')
        for i in range(n):
            row=d[12+96*i:108+96*i]
            key=row[80:96].split(b'\0')[0].decode('ascii')
            stats[key]=struct.unpack_from('>I4xI',row,4)
        dirs.update({p.name.lower():p for p in param.parent.iterdir() if p.is_dir() and p.name.startswith('DLL_')})
    names=set(t for r in json.loads((out.parent/'worlds.json').read_text()) for t in r['actors'])
    names-=set(SOURCES)|{'troop','zombi'}
    result=[];missing=[]
    for key in sorted(names):
        check(re.fullmatch('[a-zA-Z0-9_]+',key) is not None,'asset key')
        if key in special:
            missing.append(key);continue
        folder=dirs.get(aliases.get(key,key).replace('DLL_Fu','DLL_').lower())
        if folder is None:missing.append(key);continue
        files=[p for p in folder.iterdir() if p.suffix.lower()=='.opd']
        rigs=[p for p in folder.iterdir() if p.suffix.lower()=='.jnt2']
        if len(files)!=1 or len(rigs)!=int(key in rig_motion):
            missing.append(key);continue
        if rigs:
            frames=articulated(key,files[0],rigs[0])
        else:
            a=Local(files[0])
            steps=a.sequences[motion.get(key,0)]
            frames=[(t,mirror(a.render(k))) for k,t in steps if t and a.frames[k]]
        if not frames:
            missing.append(key);continue
        check(all(dt>0 and pic.getchannel('A').getbbox() for dt,(_,_,pic) in frames),
              'empty actor sprite '+key)
        _,(x,y,im)=frames[0]
        l,t,r,b=im.getbbox() or (0,0,im.width,im.height)
        shift=y+b
        frames=[(dt,(dx,dy-shift,img)) for dt,(dx,dy,img) in frames]
        write(out,'unit_'+key,{0:frames})
        verify_atlas(out,'unit_'+key,{0:frames})
        hp,power=stats[key]
        check(hp>0 and hp<=100000 and power<100000,'health')
        result.append('{"%s",%d,%d,%d,%d,%d,%d,%d,%s},'%(key,hp,power,x+l,t-b,r-l,b-t,sum(dt for dt,_ in frames),'false' if key in air else 'true'))
    (out.parent/'species.inc').write_text('inline constexpr Species species[]={\n'+'\n'.join(result)+'\n};\n')
    print('extra',len(result),'existing',len(SOURCES)+2,'pending',len(missing),missing)
if __name__=='__main__':bundle(*map(Path,sys.argv[1:]))
