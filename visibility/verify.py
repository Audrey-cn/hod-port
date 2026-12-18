"""Compare every emitted tile against independent scalar-alpha predicates."""
from pathlib import Path
import sys
import numpy as np
from PIL import Image
from export import masks,rectangles

def reach(signal):
    # Explicit 25-sample support with GL_CLAMP_TO_EDGE semantics.
    h,w=signal.shape
    extended=np.pad(signal,((2,2),(2,2)),mode='edge')
    out=np.zeros_like(signal)
    for dy in range(5):
        for dx in range(5):
            out |= extended[dy:dy+h,dx:dx+w]
    return out

def predicates(bg,fg):
    see_fg=reach(fg!=255)
    yield see_fg & reach(bg!=255)
    yield see_fg & reach(bg!=0)
    yield reach(fg!=0)

def validate(target,rects):
    h,w=target.shape
    drawn=np.zeros_like(target)
    for x,y,dx,dy in rects:
        assert 0<=x<x+dx<=w and 0<=y<y+dy<=h
        assert not (x%64 or y%64)
        assert x+dx==w or (x+dx)%64==0
        assert y+dy==h or (y+dy)%64==0
        area=drawn[y:y+dy,x:x+dx]
        assert not area.any(),('overlap',x,y,dx,dy)
        area[:]=True
    assert not (target & ~drawn).any(),'uncovered potentially contributing pixel'
    for y in range(0,h,64):
        for x in range(0,w,64):
            tile=drawn[y:y+64,x:x+64]
            assert tile.all() if target[y:y+64,x:x+64].any() else not tile.any()
    for x,y,dx,dy in rects:
        if x:assert not drawn[y:y+dy,x-1].any()
        if x+dx<w:assert not drawn[y:y+dy,x+dx].any()
        assert not any((a==x and c==dx and b==y+dy) for a,b,c,d in rects)
    return int(drawn.sum())

def synthetic():
    bg=np.zeros((129,193),dtype=np.uint8)
    fg=bg.copy()
    def check():
        cases=list(predicates(bg,fg))
        for expected,mask in zip(cases,masks(Image.fromarray(bg),Image.fromarray(fg))):
            assert np.array_equal(expected,np.asarray(mask)>0)
            validate(expected,list(rectangles(mask)))
        return cases
    empty=check()
    assert empty[0].all() and not empty[1].any() and not empty[2].any()
    bg[:,:64]=255
    fg[:,64:]=255
    seam=check()[0]
    assert seam[:,62:66].all() and not seam[:,:62].any() and not seam[:,66:].any()
    bg[:]=255
    fg[:]=255
    opaque=check()
    assert not opaque[0].any() and not opaque[1].any() and opaque[2].all()
    bg[64,63]=254
    fg[64,64]=254
    mixed=check()
    assert mixed[0][64,64] and mixed[1][64,64]
    bg[:]=0
    fg[:]=0
    bg[0,-1]=1
    fg[-1,0]=1
    edge=check()
    assert edge[1][0,-1] and edge[2][-1,0] and not edge[1][0,0]
    print('PASS partial alpha, complementary seams, empty/opaque maps and clipped edge tiles')

def verify(assets):
    bg,fg=(np.asarray(Image.open(assets/(name+'.png')).getchannel('A')) for name in ('bg','fg'))
    assert bg.shape==fg.shape==(2432,4320)
    layers=[[],[],[]]
    for line in (assets/'visibility.txt').read_text('ascii').splitlines():
        layer,x,y,w,h=map(int,line.split())
        assert 0<=layer<3
        layers[layer].append((x,y,w,h))
    for layer,target in enumerate(predicates(bg,fg)):
        n=validate(target,layers[layer])
        print(f'PASS layer {layer}: {target.sum()} potentially visible pixels, {n} tile pixels, '
              f'{len(layers[layer])} rectangles, 0 uncovered, 0 overlapping')
    for left,top,width,height in [(80,2072,640,360),(864,2000,640,360),(620,1788,640,360),(0,0,1280,720)]:
        summary=[]
        for rects in layers:
            areas=[max(0,min(x+w,left+width)-max(x,left))*max(0,min(y+h,top+height)-max(y,top))
                   for x,y,w,h in rects]
            summary.append(f'{sum(bool(a) for a in areas)} rects / {sum(areas)/(width*height):.1%}')
        print(f'{width}x{height} at ({left},{top}), draw coverage 0/1/2:',', '.join(summary))

if __name__=='__main__':
    if not __debug__:raise RuntimeError('enable assertions')
    synthetic()
    verify(Path(sys.argv[1]))
