"""Compile local, non-rendering OPD body records for ambient.cpp."""
from pathlib import Path
import struct,sys,os
from export_more import SOURCES, FOOT, with_detached
from export_actors import section,sequences,check

def parameters(data):
    table=(data/'enemy/EnemyParam.dat').read_bytes()
    tag,version,count=struct.unpack_from('>4sII',table)
    check(tag==b'ENEM' and version==1 and len(table)==12+96*count, 'unsupported enemy table')
    result={}
    for i in range(count):
        row=table[12+96*i:108+96*i]
        name=row[80:].split(b'\0')[0].decode('ascii')
        check(name not in result,'duplicate enemy parameter')
        result[name]=struct.unpack_from('>I4xI',row,4)
    return result

def enemies(data):
    return {name:hp for name,(hp,power) in parameters(data).items()}

def opdboxes(raw):
    return [rects[0] if rects else None for rects in rectangles(raw)]

def rectangles(raw):
    n,h,box,part=struct.unpack_from('>HBBB',raw)
    check((h,box,part)==(45,8,22),'bad OPD layout')
    pos=16
    boxes=[]
    for i in range(n):
        cx,cy=struct.unpack_from('>hh',raw,pos+33)
        nb,nq=struct.unpack_from('>HH',raw,pos+39)
        pos+=h
        rects=[]
        for j in range(nb):
            x,y,w,height=struct.unpack_from('>4h',raw,pos+j*box)
            check(0<w<=512 and 0<height<=512,'invalid OPD rectangle')
            rects.append((x-cx,y-cy,w,height))
        boxes.append(rects)
        pos+=box*nb+part*nq
    check(pos==len(raw),'truncated OPD frames')
    return boxes

def generate(data):
    stats=parameters(data)
    poses=[]
    clips=[]
    kinds=[]
    for name,source in SOURCES.items():
        f=(data/'opd'/source).read_bytes()
        boxes=rectangles(section(f,0x3c))
        seqs=with_detached(name,sequences(section(f,0x44)))
        hp,power=stats[name]
        shift,free=FOOT.get(name,(0,()))
        check(1<=hp<=100000 and 0<=power<10000 and len(seqs)>0,'missing normal HP/actions')
        kinds.append(f'{{"{name}",{hp},{power},{len(clips)},{len(seqs)}}}')
        for idx,steps in enumerate(seqs):
            start=len(poses)
            age=0
            for frame,d in steps:
                if not d:continue
                age+=d
                dims=[]
                for j in range(2):
                    if j<len(boxes[frame]):
                        x,y,w,h=boxes[frame][j]
                        if idx not in free:y-=shift
                        dims.append((x,y,w,h))
                    else:dims.append((0,0,0,0))
                poses.append('{%d,{%s},{%s}}'%(age,*[','.join(map(str,b)) for b in dims]))
            check(age>0,'empty clip')
            clips.append('{%d,%d,%d}'%(start,len(poses),age))
    return ''.join('constexpr '+t+' '+a+'[]={\n'+',\n'.join(r)+'\n};\n' for t,a,r in [('Pose','poses',poses),('Clip','clips',clips),('Kind','kinds',kinds)])

if __name__=='__main__':
    os.umask(0o077)
    private=Path(__file__).resolve().parent/'private'
    private.mkdir(mode=0o700,exist_ok=True)
    path=private/'enemies.inc'
    result=generate(Path(sys.argv[1]))
    path.write_text(result,encoding='ascii')
    print('actors',len(SOURCES),'private bytes',len(result))
