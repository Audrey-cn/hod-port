"""Compare packed item sprites with visible pixels decoded from the original DDS."""
from pathlib import Path
import sys
from PIL import Image

def verify(data,out):
    if not __debug__:raise RuntimeError('enable assertions')
    dds=(data/'gimmick/icon/icon00_item.dds').read_bytes()
    original={}
    for j in range(256*128):
        high,low=dds[128+2*j:130+2*j]
        if high<128:continue
        r=(high&127)//4
        g=8*(high%4)+low//32
        b=low%32
        original[j%256,j//256]=tuple(c*8+c//4 for c in (r,g,b))+(255,)
    atlas=Image.open(out/'item.png')
    found={}
    seen=set()
    for line in (out/'item.txt').read_text('ascii').splitlines():
        index,n,u,v,w,h,dx,dy=map(int,line.split())
        assert n==1 and 0<=index<128 and index not in seen
        assert -8<=dx and dx+w<=8 and -16<=dy and dy+h<=0
        seen.add(index)
        left,top=16*(index%16)+8+dx,16*(index//16)+16+dy
        for i,rgba in enumerate(atlas.crop((u,v,u+w,v+h)).getdata()):
            if rgba[3]: found[left+i%w,top+i//w]=rgba
    assert {55,21,8,31}<=seen and original==found
    print('PASS item DDS',len(seen),'nonempty cells,',len(found),'visible pixels')
if __name__=='__main__':verify(Path(sys.argv[1]),Path(sys.argv[2]))
