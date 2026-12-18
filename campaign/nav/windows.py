"""Independent raw contact audit. This does not infer original projectile timing."""
from pathlib import Path
from collections import Counter, defaultdict
from itertools import groupby
import os,struct,sys,subprocess

def expect(value,why):
    if not value:
        raise ValueError(why)

def unpack(blob,fmt,at):
    return struct.unpack_from('>'+fmt,blob,at)

def read_opd(path):
    blob=path.read_bytes()
    clips,boxes=[],[]
    off,n=unpack(blob,'II',0x3c)
    count,h,b,p=unpack(blob,'HBBB',off)
    expect((h,b,p)==(45,8,22),'OPD palette or frame stride')
    cur=off+16
    for _ in range(count):
        cx,cy,res,num,parts,end=unpack(blob,'hh4H',cur+33)
        expect(res==end==0,'nonzero frame flags')
        cur+=h
        row=[]
        for _ in range(num):
            x,y,w,hgt=unpack(blob,'4h',cur)
            row.append((x-cx,y-cy,w,hgt))
            cur+=b
        boxes.append(row)
        cur+=parts*p
    expect(cur==off+n,'frame extent')
    off,n=unpack(blob,'II',0x44)
    count,h,k=unpack(blob,'HBB',off)
    expect((h,k)==(39,21),'OPD timeline stride')
    cur=off+16
    for _ in range(count):
        num,ctl=unpack(blob,'HI',cur+33)
        expect(ctl==0,'nonzero clip control')
        cur+=h
        clip=[]
        for _ in range(num):
            frame,dt=unpack(blob,'HH',cur)
            expect(blob[cur+4:cur+k]==bytes.fromhex('0000000000000100000001000000000000'),'new transform or marker')
            if dt:clip.append((frame,dt))
            cur+=k
        clips.append(clip)
    expect(cur==off+n,'timeline extent')
    return clips,boxes

def read_rig(path):
    raw=path.read_bytes()
    joints,_,draw,contacts,poses,extra,n=unpack(raw,'7B',38)
    p=48+joints*4+poses*(2+joints*4)
    rects=[unpack(raw,'BB',p+i*8+3) for i in range(contacts)]
    p+=contacts*8+extra*4+draw
    clips=[]
    for _ in range(n):
        count=raw[p];p+=1
        clips.append([unpack(raw,'BB',p+i*3) for i in range(count)])
        p+=count*3
    expect(p==len(raw),'rig extent')
    return clips,rects

def span(clip):
    return [f for f,d in clip for _ in range(d)]

def windows(active):
    result=[];start=0
    for state,values in groupby(active):
        end=start+len(list(values))
        if state:result.append((start,end))
        start=end
    return result

def show(v):
    return ','.join('[%d,%d)'%r for r in v) or '-'

def audit(data,dlc,probe):
    soma,player_boxes=read_opd(data/'opd/player/soma/p_soma.opd')
    slide=soma[22]
    expect([f for f,_ in slide]==list(range(109,116)) and
           [d for _,d in slide]==[3,3,3,3,10,10,10],'Soma slide timing')
    expect(all(player_boxes[f][0][1::2]==(-16,12) for f,_ in slide),'Soma slide body')
    print('Soma 22: original frames 109..115, 42 ticks, body top -16 height 12')
    source=[None]+[data/'opd'/k for k in (
        'boss/puppet/p_puppet.opd','enemy/last/p_last.opd','enemy/brau/p_brau00.opd',
        'boss/death/p_death.opd','boss/X1DR00/P_X1DR00.OPD','boss/asyu/p_asyu.opd')]
    for key in ('DLL_region/p_region.opd','DLL_PsBeel/P_BEL.OPD',
                'DLL_FcDracula/p_FCdracula.opd','DLL_ryukotsu/p_ryukotsu.opd'):
        f,=dlc.glob('*stagepack*/data/enemy/'+key)
        source.append(f)
    source.extend([data/'opd/boss/X1DR01/P_X1DR01.OPD',data/'opd/boss/DRA3/P_DRA3.OPD'])
    runtime=defaultdict(list)
    for line in subprocess.check_output([str(probe),'boxes'],text=True).splitlines():
        i,a,t,first,*rects=map(int,line.split())
        row=runtime[i,a]
        expect(len(row)==t,'C++ sample gap')
        row.append((first,tuple(rects[:4]),tuple(rects[4:])))
    expect(len(runtime)==43,'all 13 forms and four movement clips')
    for (i,a),row in runtime.items():
        if a%3==0 and not (i==9 and a>=6):
            expect(all(first==-1 and attack==(0,0,0,0) for first,_,attack in row),'idle attack')
    raw={i:read_opd(src) for i,src in enumerate(source) if src}
    rig,rigdims=read_rig(next(source[2].parent.glob('*.jnt2')))
    # Each tuple is a source motion and a box number. An explicit extra
    # rectangle that appears and disappears in the asset is distinguished
    # from a window selected by the host from continuously present boxes.
    selected={
        (1,0):((6,0),(3,0)), (2,0):((21,None),(6,None)),
        (3,0):((21,0),(22,0)),(4,0):((21,2),(13,2)),
        (5,0):((0,1),(2,1)),(5,1):((1,0),(3,0)),(5,2):((4,0),(4,0)),
        (6,0):((42,1),(50,1)),(7,0):((9,None),(1,None)),
        (8,0):((1,1),(2,0)),(9,0):((3,None),(3,None)),
        (9,1):((9,1),(11,1),(6,1),(7,1),(8,1),(10,1)),(10,0):((9,1),(10,0))}
    direct={(4,2),(6,1),(6,2),(10,1)}|{(9,a) for a in range(4,10)}
    totals=Counter();direct_ticks=active_ticks=0
    for (i,form),pairs in selected.items():
        idx=(5,11,12)[form] if i==5 else i
        clips,boxes=raw[idx]
        for mode,(seq,slot) in enumerate(pairs,1):
            a=form*3+mode
            label='s%d.a%d'%(i,a)
            row=runtime[i,a]
            clock=rig[seq] if i==2 else clips[seq]
            frames=span(clock)
            edges={0}
            def boundaries(c):
                t=0
                for _,dt in c:
                    t+=dt;edges.add(t)
            boundaries(clock)
            if i==1:
                face=clips[3];hand=clips[6 if mode==1 else 4]
                boundaries(face);boundaries(hand)
                frames+=[frames[-1]]*(max(len(span(hand)),len(span(face)))-len(frames))
            expect(len(frames)==len(row),label+' duration')
            recorded=windows(bool(attack[2]) for _,_,attack in row)
            if i==9 and not form:
                expect(not recorded and all(first==-1 for first,_,_ in row),label+' detached fire')
                expect(clock==[(3,31),(4,88)],label+' original fire key timing')
                expect(all(body[2:]==boxes[0][0][2:] for _,body,_ in row),label+' head box')
                totals['detached-fire']+=1
                print(label,'detached-fire track=3 pose4=31 no baked hit')
                continue
            expect(recorded and all(t in edges for v in recorded for t in v),label+' contact edge')
            expect(all(first==recorded[0][0] for first,_,_ in row),label+' first contact')
            category='selected'
            if (i,a) in direct:category='direct'
            elif i==2:category='rig-selection'
            elif i==7:category='sprite-extent'
            observed=[]
            for t,(_,body,hit) in enumerate(row):
                src=boxes[frames[t]] if i!=2 else []
                rect=src[slot] if slot is not None and slot<len(src) else None
                observed.append(bool(rect))
                if category=='direct':
                    direct_ticks+=1
                    expect(bool(hit[2])==bool(rect),label+' source slot changed at '+str(t))
                    if rect:
                        active_ticks+=1
                        # Subtract the body anchor to cancel the atlas trim
                        # and compare the entire mirrored contact geometry.
                        bx,by,bw,bh=src[0];x,y,w,h=rect
                        expect(body[2:]==(bw,bh) and
                               (hit[0]-body[0],hit[1]-body[1],*hit[2:])==(bx+bw-x-w,y-by,w,h),
                               label+' direct contact geometry at '+str(t))
                if hit[2]:
                    if category=='rig-selection':expect(hit[2:] in rigdims,label+' rig dimensions')
                    elif category!='sprite-extent':
                        expect(rect and hit[2:]==rect[2:],label+' source dimensions')
            original=show(windows(observed)) if slot is not None else 'n/a'
            print(label,category,'track='+str(seq),'slot='+str(slot),'ticks='+str(len(row)),
                  'source-slot='+original,'runtime-contact='+show(recorded))
            totals[category]+=1
    print('raw OPD files=12 JNT2 files=1, all per-key tails are identity transforms')
    print('timelines=30 idle=13',dict(totals),'direct_ticks='+str(direct_ticks),'direct_active='+str(active_ticks))
    print('Direct compares slot presence, size and body-relative mirrored placement. No projectile markers established.')

if __name__=='__main__':
    os.umask(0o077)
    if len(sys.argv)!=4:raise SystemExit('windows.py DATA DLC CHECK_BINARY')
    audit(*map(Path,sys.argv[1:]))
