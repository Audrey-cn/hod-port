"""Verify the final packed cells directly against all six original color DDS records."""
import struct,sys,zlib
from pathlib import Path
from PIL import Image
root=Path(__file__).resolve().parent.parent
sys.path.insert(0,str(root))
from core.worlds import layers
source=Path(sys.argv[1])
out=root/'private/assets'
atlas=Image.open(out/'devices23.png')
assert max(atlas.size)<=4096
matched=set()
for line in (out/'devices23.txt').read_text().splitlines():
    action,t,x,y,w,h,dx,dy=map(int,line.split())
    assert t>0 and 0<x<x+w<=atlas.width and 0<y<y+h<=atlas.height
    if not 14<=action<=19:continue
    i=action-14
    key=f'cell{i//3}_0{(1,0,2)[i%3]}'
    blob=(source/'arc'/(key+'.arc')).read_bytes()
    _,pos,n,count=struct.unpack_from('>4I',blob,16)
    original=zlib.decompress(blob[pos:pos+count])
    assert len(original)==n and w==h==(32<<(i%3))
    assert atlas.crop((x,y,x+w,y+h)).tobytes()==layers(original,(w,h)).tobytes()
    matched.add(i)
assert len(matched)==6
print('PASS all six color ARC/DDS images match final atlas pixel for pixel. Atlas',atlas.size)
