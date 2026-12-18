"""Independent atlas, timing and C++ selector parity checks."""
from collections import defaultdict
from pathlib import Path
from PIL import Image
import sys,os
from effects import export

data,dlc=map(Path,sys.argv[1:])
dst=Path(__file__).resolve().parent/'private'
out=dst/'fx'
export(data,out,dlc)
expected=set(map(int,(dst/'cast.ids').read_text().split()))
atlas=Image.open(out/'effects.png').convert('RGBA')
assert atlas.width<=512 and atlas.height<=2048
clips=defaultdict(list)
for line in (out/'effects.txt').read_text().splitlines():
    key,n,x,y,w,h,dx,dy=map(int,line.split())
    assert key>0 and 1<=n<=100000
    assert 0<x<x+w<atlas.width and 0<y<y+h<atlas.height
    assert atlas.crop((x,y,x+w,y+h)).getbbox()==(0,0,w,h)
    clips[key].append((n,dx,dy,w,h))
assert expected|{3001,3002,3003,3004}==set(clips)
for key,values in clips.items():
    # One consistent pivot for each frame of each animation. A mirrored
    # orientation must have identical visible extents, to rounding.
    for sign in (-1,1):
        bounds=[(dx if sign>0 else -dx-w,dy,w,h) for _,dx,dy,w,h in values]
        assert abs(min(x for x,y,w,h in bounds)+max(x+w for x,y,w,h in bounds))<=1
        assert abs(min(y for x,y,w,h in bounds)+max(y+h for x,y,w,h in bounds))<=1
    assert 1<=sum(v[0] for v in values)<=100000
assert set(int(r.split()[0]) for r in (dst/'effects.tsv').read_text().splitlines())==set(clips)
assert len(expected)==141
print('all 141 C++ action IDs and four transitions, source sprite bounds and facing pivots OK')
