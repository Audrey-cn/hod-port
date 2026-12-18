"""Decode owned SP resources, including the original indexed KTMDL strip.
Only derived local assets go under private/. No artwork is bundled in source.
"""
from pathlib import Path
import sys,struct,zlib,math
root=Path(__file__).resolve().parents[1]
sys.path[:0]=[str(root),str(root/'actors'),str(root/'map'),str(root/'roster'),str(root/'hud')]
from roster.effects import Sheet
from export_hud import surface
from export_actors import write
from export_map import decode_blocks

def holy(data,out):
    archive=(data/'arc/sp00.arc').read_bytes()
    def member(i):
        _,o,n,c=struct.unpack_from('>4I',archive,16+i*16)
        body=archive[o:o+c]
        if c!=n:body=zlib.decompress(body)
        if not n or len(body)!=n:raise ValueError('bad SP00 member')
        return body
    b=member(0)
    def word(i):return struct.unpack_from('>I',b,i)[0]
    base=word(0x78)
    count,stride=word(0x1e4),b[0x1e9]
    start,size=word(0x200),word(0x204)
    if (count,stride,start,size)!=(537,20,0x2bd0,910):raise ValueError('unknown SP00 geometry')
    vertices=[]
    for x,y,z,_,u,v in struct.iter_unpack('>3fI2e',b[base:base+count*stride]):
        if not all(math.isfinite(q) and abs(q)<2 for q in (x,y,z,u,v)):raise ValueError('bad vertex')
        vertices.append(' '.join('%.9g'%q for q in (x,y,z,u,v)))
    indices=struct.unpack_from('>%dH'%size,b,0x200+start)
    if max(indices)>=count:raise ValueError('SP00 index out of range')
    (out/'holy26.txt').write_text('\n'.join(vertices)+'\n'+' '.join(map(str,indices))+'\n')
    raw=bytearray(member(1)[:128+131072])
    if struct.unpack_from('<II',raw,12)!=(512,512):raise ValueError('bad SP00 dimensions')
    struct.pack_into('<7I',raw,4,124,0x1007,512,512,0,0,0)
    decode_blocks(raw,512,512,b'DXT1').save(out/'holy26.png')
    print('sp00 vertices',count,'strip',size,'triangles',sum(len(set(indices[i-2:i+1]))==3 for i in range(2,size)))
def export(data,out):
    holy(data,out)
    sp=data/'opd/skill/sp'
    clips={}
    for k,fmt,sizes in [(1,'ARGB',[(24,24),(64,64),(128,64),(64,64)]),
                        (2,'DXT3',[(128,128)]*2),
                        (4,'A1R5G5B5',[(128,144)]*2+[(128,128)]*4),
                        (5,'DXT3',[(128,144)]*2+[(128,128)]*4+[(128,144)])]:
        for j,(w,h) in enumerate(sizes):
            im=surface(sp/('sp%02d_%02d.dds'%(k,j)),(w,h),fmt)
            def rect(x,y,w,h):return (-w//2,-h//2,im.crop((x,y,x+w,y+h)))
            key=k*100+j
            if k<4:clips[key]=[(1,rect(0,0,w,h))]
            elif h==144:
                clips[key]=[(2,rect(0,0,128,48)),(2,rect(0,48,128,48))]
                clips[key+10]=[(1,rect(0,96,64,48))]
            elif j in (2,3):
                clips[key]=[(2,rect(x,y,48,48)) for x,y in [(0,0),(48,0),(0,48)]]
                clips[key+10]=[(2,rect(x,96,32,32)) for x in (0,32)]
                clips[key+20]=[(1,rect(64,64,64,64))]
            else:clips[key]=[(2,rect(x,y,64,64)) for x,y in [(0,0),(64,0),(0,64)]]
    clips[300]=[(1,Sheet(data/'opd/skill/uy/p_uy00.opd').render(15))]
    for n in (6,7,8):
        a=Sheet(sp/('p_sp%02d.opd'%n))
        for i,seq in enumerate(a.sequences):
            clips[100*n+i]=[(t,a.render(f)) for f,t in seq if t]
    write(out,'union26',clips)
    print('SP01..08',len(clips),'clips',sum(len(seq) for seq in clips.values()),'steps')
if __name__=='__main__':export(*map(Path,sys.argv[1:]))
