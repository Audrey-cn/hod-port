"""P27 R3 nine-skill same-input runtime/resource comparison.

Consumes the C++ runtime stream (roster/private/check_dual nine) and compares
it with the supplied original union26 clip table and the documented controller
resources.  Covers independent resource keys/frames, both sides, terrain,
hit counts and damage; the original controller/frame ticks are checked by
check_lifecycle.py and check_objects.py.
"""
import subprocess,sys
from pathlib import Path

ROOT=Path(__file__).resolve().parents[1]
CPP=ROOT/'roster/private/check_dual'
UNION=ROOT/'private/assets/union26.txt'
HOLY=ROOT/'private/assets/holy26.txt'

# UNON power/interval/hit limit from roster/private/dual.inc and original
# functions sub_82533878/sub_82533C60 (R2); lock ticks from programs[].
ACTIONS={
 0:dict(power=45,interval=18,hits=12,lock=240,init=360,stop=360,
        keys={0}),
 1:dict(power=130,interval=50,hits=4,lock=210,init=223,stop=223,
        keys={100,101,102,103}),
 2:dict(power=130,interval=50,hits=4,lock=180,init=108000,stop=220,
        keys={200,201}),
 3:dict(power=16,interval=1,hits=45,lock=180,init=192,stop=192,
        keys={300}),
 4:dict(power=50,interval=20,hits=8,lock=180,init=211,stop=211,
        keys={400,401,402,404,410,411,412,413,422,423}),
 5:dict(power=50,interval=20,hits=8,lock=180,init=241,stop=241,
        keys={500,501,502,504,505,506,510,511,512,513,516,522,523}),
 6:dict(power=40,interval=12,hits=15,lock=180,init=180,stop=180,
        keys={600,601,602,603,604,605,606,607,608,609,610,611}),
 7:dict(power=40,interval=30,hits=10,lock=60,init=3601,stop=297,
        keys={700,704}),
 8:dict(power=80,interval=9,hits=3,lock=80,init=104,stop=104,
        keys={800,801,802}),
}

def clips():
    out={}
    for line in UNION.read_text().splitlines():
        t=line.split()
        if not t:continue
        key,dur=int(t[0]),int(t[1])
        out.setdefault(key,[]).append(dur)
    return out

def frame_at(durs,tick):
    tick%=sum(durs)
    lo=0
    for i,d in enumerate(durs):
        lo+=d
        if tick<lo:return i
    raise AssertionError((durs,tick))

def main():
    assert UNION.exists() and HOLY.exists()
    # Original derived assets: SP00 cross mesh has 537 vertices / 910 indices.
    holy=HOLY.read_text().splitlines()
    assert len(holy)==538 and all(len(holy[i].split())==5 for i in range(537)) and len(holy[537].split())==910
    seq=clips()
    raw=subprocess.check_output([str(CPP),'nine'],text=True).splitlines()
    runs={};parts={};ready={};terrain=None;frames={};sides={}
    for line in raw:
        tok=line.split()
        if tok[0]=='RUN':
            id_,dir_=int(tok[1]),int(tok[2])
            runs[(id_,dir_)]={k:int(v) for k,v in (x.split('=') for x in tok[3:])}
        elif tok[0]=='FRAME':
            id_,dir_,t=map(int,tok[1:4])
            row={k:int(v) for k,v in (x.split('=') for x in tok[4:10])}
            keys=tok[10][5:].split(',')
            row['keys']=set() if keys==['-'] else {int(k) for k in keys}
            frames.setdefault((id_,dir_),[]).append((t,row))
            sides.setdefault((id_,dir_),0)
            sides[(id_,dir_)]|=row['sides']
        elif tok[0]=='PART':
            id_,dir_,t,variant,kind,index,age,key,frame=map(int,tok[1:10])
            x,y,rx,ry=map(float,tok[10:14]);hits,rdy=map(int,tok[14:16])
            if age!=0 and id_!=8: pass
            parts.setdefault((id_,dir_),[]).append(
                (t,variant,kind,index,age,key,frame,x,y,rx,ry,hits,rdy))
            ready.setdefault((id_,dir_),(False,False))
            if rdy:
                la,rb=ready[(id_,dir_)]
                ready[(id_,dir_)]=(la or variant==0,rb or variant==1)
        elif tok[0]=='TERRAIN':
            terrain={k:int(v) for k,v in (x.split('=') for x in tok[2:])}
    assert len(runs)==18 and len(parts)==18 and len(frames)==18
    for id_,a in ACTIONS.items():
        for dir_ in (-1,1):
            rows=frames[(id_,dir_)]
            r=runs[(id_,dir_)]
            # Every active tick is streamed in order; visibility, damage
            # windows, canHit and resource keys stay synchronized.
            assert [t for t,_ in rows]==list(range(len(rows))),(id_,dir_)
            assert len(rows)==r['stop'],(id_,dir_,len(rows),r['stop'])
            assert sides[(id_,dir_)]==3,(id_,dir_,sides[(id_,dir_)])
            for t,row in rows:
                assert row['keys']<=a['keys'],(id_,dir_,t,row['keys'],a['keys'])
                if row['parts']>0:
                    assert row['keys'] and row['keys']<=a['keys'],(id_,dir_,t,row['keys'],a['keys'])
                else:
                    assert row['keys']==set() and row['ready']==0 and row['open']==0,(id_,dir_,t,row)
                assert row['canHit']==int(row['ready']>0),(id_,dir_,t,row)
                if row['ready']:
                    assert row['open']>0 and row['canHit'],(id_,dir_,t,row)
                if id_==2 and t>=100:
                    assert row['ready']==0 and row['open']==0 and row['canHit']==0,(id_,dir_,t,row)
                if id_==5 and t>=181:
                    assert row['ready']==0 and row['canHit']==0,(id_,dir_,t,row)
    for id_,a in ACTIONS.items():
        for dir_ in (-1,1):
            r=runs[(id_,dir_)]
            assert r['lock']==a['lock'],(id_,r,a)
            assert r['initTtl']==a['init'],(id_,r,a)
            assert r['stop']==a['stop'],(id_,r,a)
            assert r['hits']>0 and r['totalDamage']==r['hits']*a['power'],(id_,r,a)
            # Both sides exist and are independently damage-ready on sampled frames.
            assert ready[(id_,dir_)]==(True,True),(id_,dir_,ready[(id_,dir_)])
            seen_keys=set();seen_frames={}
            for row in parts[(id_,dir_)]:
                t,variant,kind,index,age,key,frame,x,y,rx,ry,hits,rdy=row
                assert key in a['keys'],(id_,dir_,t,kind,key,a['keys'])
                assert frame>=0 and rx>=0 and ry>=0
                if key:
                    assert key in seq,(id_,dir_,key)
                    frame_at(seq[key],frame)
                seen_keys.add(key);seen_frames.setdefault(key,set()).add(frame)
            if id_==0:assert seen_keys=={0}
            if id_==1:assert 100 in seen_keys
            if id_==2:
                # 200 wave surface and 201 core both present; after cancel at
                # update100 parts remain alive in fade with ready=0.
                assert seen_keys=={200,201}
                assert any(t==99 and rdy for t,v,k,i,a,key,fr,x,y,rx,ry,h,rdy in parts[(id_,dir_)])
                assert all(not rdy for t,v,k,i,a,key,fr,x,y,rx,ry,h,rdy in parts[(id_,dir_)] if t>=100)
            if id_==4:
                assert any(k<0 and key==402 for t,v,k,i,a,key,fr,x,y,rx,ry,h,rdy in parts[(id_,dir_)])
                assert any(k>=0 and key==400 for t,v,k,i,a,key,fr,x,y,rx,ry,h,rdy in parts[(id_,dir_)])
            if id_==5:
                assert any(k<0 and key==502 for t,v,k,i,a,key,fr,x,y,rx,ry,h,rdy in parts[(id_,dir_)])
                assert any(k>=0 and key==500 for t,v,k,i,a,key,fr,x,y,rx,ry,h,rdy in parts[(id_,dir_)])
                # +532=1 at181 closes the damage window; children 1..3
                # still shrink/live to the t240 endpoint.
                assert all(not rdy and h==0 for t,v,k,i,a,key,fr,x,y,rx,ry,h,rdy in parts[(id_,dir_)] if t>=181 and k>=0)
                assert any(t==240 and rdy==0 and rx>0 for t,v,k,i,a,key,fr,x,y,rx,ry,h,rdy in parts[(id_,dir_)] if k>=0 and i>0)
            if id_==7:
                assert seen_keys=={700,704}
            if id_==8:
                # Frame selector: <5 ->800(t), 5..ttl-16 ->801(t-5),
                # last 15 ticks ->802(t+15-ttl).
                assert seen_keys=={800,801,802}
                for t,v,k,i,ag,key,fr,x,y,rx,ry,h,rdy in parts[(id_,dir_)]:
                    assert 0<=ag<36
                    if key==800:assert fr==ag and ag<5
                    elif key==801:assert fr==ag-5 and 5<=ag<21
                    else:assert key==802 and fr==ag+15-36 and ag>=21
    assert terrain=={'floor':208,'checked':48,'found':33,'snapped':33,'missed':15,'stop':297},terrain
    total_frames=sum(len(v) for v in frames.values())
    print(f'PASS P27 R4 nine runtime/resources: 9 skills x 2 dirs; independent SP01..08 frames, '
          f'left/right ready overlap, {total_frames} per-tick frame rows, '
          f'terrain floor={terrain["floor"]} snap {terrain["snapped"]}/{terrain["found"]}, '
          f'hit counts/damage match UNON powers')
if __name__=='__main__':
    if not __debug__:raise RuntimeError('enable assertions')
    main()
