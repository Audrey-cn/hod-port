"""Conservative, world-space coverage for a pair of static alpha layers."""
from pathlib import Path
import os
import sys
from PIL import Image,ImageChops,ImageFilter

TILE=64
RADIUS=2

def load(path):
    with Image.open(path) as src:
        if src.mode!='RGBA':raise ValueError('expected RGBA map')
        return src.getchannel('A')

def masks(bg,fg):
    if bg.size!=fg.size:raise ValueError('background and foreground sizes differ')
    kernel=2*RADIUS+1
    present=[0]+[255]*255
    transmits=[255]*255+[0]
    # Both layers are independently filtered. Complementary opaque texels
    # can still transmit the far layer at a fractional camera position.
    through_fg=fg.filter(ImageFilter.MinFilter(kernel)).point(transmits)
    through_bg=bg.filter(ImageFilter.MinFilter(kernel)).point(transmits)
    yield ImageChops.darker(through_fg,through_bg)
    del through_bg
    has_bg=bg.filter(ImageFilter.MaxFilter(kernel)).point(present)
    yield ImageChops.darker(through_fg,has_bg)
    del through_fg,has_bg
    yield fg.filter(ImageFilter.MaxFilter(kernel)).point(present)

def runs(mask,y):
    w,h=mask.size
    start=None
    for x in range(0,w,TILE):
        box=(x,y,min(x+TILE,w),min(y+TILE,h))
        if mask.crop(box).getbbox():
            if start is None:start=x
        elif start is not None:
            yield start,x
            start=None
    if start is not None:yield start,w

def rectangles(mask):
    # Keep one open rectangle per horizontal run and close it exactly
    # when the next row no longer has an identical interval.
    active={}
    for y in range(0,mask.height,TILE):
        current={}
        for span in runs(mask,y):
            current[span]=active.pop(span,y)
        for (x,end),top in active.items():yield x,top,end-x,y-top
        active=current
    for (x,end),top in active.items():yield x,top,end-x,mask.height-top

def export(assets):
    bg,fg=(load(assets/(name+'.png')) for name in ('bg','fg'))
    lines=[]
    area=bg.width*bg.height
    for layer,mask in enumerate(masks(bg,fg)):
        rects=sorted(rectangles(mask),key=lambda r:(r[1],r[0]))
        count=sum(w*h for x,y,w,h in rects)
        print(f'layer {layer}: {len(rects)} rects, {count}/{area} px, '
              f'draw {count/area:.2%}, culled {1-count/area:.2%}')
        lines.extend(f'{layer} {x} {y} {w} {h}\n' for x,y,w,h in rects)
    (assets/'visibility.txt').write_text(''.join(lines),encoding='ascii')
    print(f'map {bg.width}x{bg.height}, {len(lines)} rectangles')

if __name__=='__main__':
    os.umask(0o077)
    if len(sys.argv)!=2:raise SystemExit('usage: export.py PRIVATE_ASSETS')
    export(Path(sys.argv[1]))
