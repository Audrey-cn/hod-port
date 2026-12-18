"""Compile the chapter-three room 16 background from its original ARC and HIT2."""
from pathlib import Path
import os
import struct
import sys
import zlib
import numpy as np
from PIL import Image

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'map'))
from export_map import decode_blocks

STAGE='stage00_02'
TILE=(512,1024)

def require(yes,label):
    if not yes:
        raise ValueError('viscera: '+label)

def texture(data):
    blob=(data/'arc/viscera.arc').read_bytes()
    require(struct.unpack_from('>4I',blob)==(0x19751120,1,2,0),'archive format')
    for index,suffix in enumerate(('', '_nrm')):
        name,start,n,size=struct.unpack_from('>4I',blob,16+16*index)
        expect=('data/gimmick/viscera/tex_viscera'+suffix+'.dds').encode()+b'\0'
        require(48<=name<128 and blob[name:name+len(expect)]==expect,'entry name')
        require(128<=start<=len(blob)-size and n==(344192,262272)[index],'stream bounds')
        decoder=zlib.decompressobj()
        raw=decoder.decompress(blob[start:start+size],n+1)
        require(decoder.eof and not decoder.unused_data and not decoder.unconsumed_tail and len(raw)==n,'zlib')
        require(raw[:4]==b'DDS ' and struct.unpack_from('<II',raw,12)==TILE[::-1] and
                raw[84:88]==b'DXT1' and struct.unpack_from('<I',raw,28)[0]==(3,0)[index],'DDS')
        if index==0:
            top=bytearray(raw[:128+TILE[0]*TILE[1]//2])
            struct.pack_into('<7I',top,4,124,0x1007,TILE[1],TILE[0],0,0,0)
            rgba=np.asarray(decode_blocks(bytes(top),*TILE,b'DXT1'))
            require(np.all(rgba[:,:,3]==255),'unexpected transparency')
    return rgba

def origin(data):
    b=(data/'stage'/(STAGE+'_set.dat')).read_bytes()
    pos,size=struct.unpack_from('>II',b,16)
    stop=pos+size
    require(b[:4]==b'SSD*' and 30<=pos<=stop<=len(b),'SET bounds')
    points=[]
    while pos<stop:
        n,x,y=struct.unpack_from('>Hhh',b,pos)
        n&=0x3fff
        require(pos+32+n<=stop,'invalid object')
        if b[pos+6:pos+32].split(b'\0',1)[0]==b'viscera':
            require(n==40,'object payload')
            points.append((x,y))
        pos+=32+n
    require(len(points)==1,'object count')
    return points[0]

def coverage(data,dest):
    hit=(data/'stage'/(STAGE+'_hit.hit2')).read_bytes()
    tag,w,h,offset=struct.unpack_from('>4sHHI',hit)
    require(tag==b'*HT*' and offset>=16 and len(hit)==offset+w*h*2,'HIT2 size')
    ids=np.frombuffer(hit,dtype=np.uint8,offset=offset).reshape(h,w,2)[:,:,0]
    mask=(ids==16)
    ys,xs=np.where(mask)
    require((xs.min(),ys.min(),xs.max()+1,ys.max()+1)==(35,41,197,124),'unexpected room')
    # Use transparent pixels from the real imported BG and FG. Opaque parts
    # within a boundary cell are subsequently covered by those original layers.
    open_pixels=np.ones((16*h,16*w),dtype=bool)
    for name in ('bg','fg'):
        with Image.open(dest/(name+'.png')) as im:
            require(im.mode=='RGBA' and im.size==(w*16,h*16),'layer dimensions')
            alpha=np.asarray(im.getchannel('A'))
            require(np.all((alpha==0)|(alpha==255)),'partial alpha')
            open_pixels&=alpha==0
    cells=open_pixels.reshape(h,16,w,16).any(axis=(1,3))
    return cells,open_pixels,mask

def connected(cells,seeds):
    seen=np.zeros_like(cells)
    h,w=cells.shape
    todo=list(seeds)
    while todo:
        x,y=todo.pop()
        if not (0<=x<w and 0<=y<h) or seen[y,x] or not cells[y,x]:
            continue
        seen[y,x]=True
        todo.extend(((x+1,y),(x-1,y),(x,y+1),(x,y-1)))
    return seen

def cavity(cells,room,cx,cy):
    # Room 16 is a gameplay boundary. Its continuous background also shows
    # behind the ceiling chains and through an opening in the east wall.
    # Work in original HIT2 cells so fine foreground details do not split it.
    sx,sy=cx//16,cy//16
    require(0<=sx<cells.shape[1] and 0<=sy<cells.shape[0] and
            room[sy,sx] and cells[sy,sx],'SET origin outside room aperture')
    active=connected(cells,[(sx,sy)])
    border=np.zeros_like(cells)
    border[[0,-1],:]=True
    border[:,[0,-1]]=True
    outside=connected(cells,[(int(x),int(y)) for y,x in np.argwhere(border&cells)])
    require(not np.any(active&outside),'cavity leaks to map boundary')
    require(not np.any(cells&room&~active),'missing room aperture')
    return active,outside

def rectangles(active,cx,cy):
    # Keep the original texel scale. Bake world-aligned cuts, so every
    # repeating texture boundary uses exactly the same shared coordinates.
    tw,th=TILE
    sx,sy=cx-tw//2,cy-th//2
    require(sx%16==0 and sy%16==0,'unaligned tile')
    pending={}
    for row in range(len(active)+1):
        y=row*16
        segments={}
        if row<len(active):
            edges=np.flatnonzero(np.diff(np.pad(active[row].astype(np.int8),1)))
            for left,right in zip(edges[::2],edges[1::2]):
                x,stop=int(left)*16,int(right)*16
                while x<stop:
                    u=(x-sx)%tw
                    edge=min(x+tw-u,stop)
                    key=(x,edge,u,(y-sy)//th)
                    segments[key]=pending.pop(key,y)
                    x=edge
        for (x,edge,u,_),top in pending.items():
            yield x,top,edge-x,y-top,1+u,1+(top-sy)%th
        pending=segments

def export(data,target):
    dest=target/STAGE
    rgba=texture(data)
    cells,transparent,room=coverage(data,dest)
    cx,cy=origin(data)
    active,outside=cavity(cells,room,cx,cy)
    ys,xs=np.where(active)
    require((xs.min(),ys.min(),xs.max()+1,ys.max()+1)==(37,29,199,124),'unexpected cavity')
    rows=list(rectangles(active,cx,cy))
    wrapped=np.pad(rgba,((1,1),(1,1),(0,0)),mode='wrap')
    checks=np.zeros_like(active,dtype=np.uint8)
    for x,y,w,h,u,v in rows:
        require(0<w<=TILE[0]+1-u and 0<h<=TILE[1]+1-v,'region overflow')
        checks[y//16:(y+h)//16,x//16:(x+w)//16]+=1
        # Test both edge texels and the 1px gutter used by bilinear GL.
        xs=(np.arange(x-1,x+w+1)-cx+TILE[0]//2)%TILE[0]
        ys=(np.arange(y-1,y+h+1)-cy+TILE[1]//2)%TILE[1]
        require(np.array_equal(wrapped[v-1:v+h+1,u-1:u+w+1],rgba[ys[:,None],xs]),'wrap seam')
    require(np.array_equal(checks,active),'gap or duplicate tile')
    expanded=lambda mask:np.repeat(np.repeat(mask,16,0),16,1)
    present=transparent&expanded(checks>0)
    require(np.array_equal(present,transparent&expanded(active)) and
            not np.any(present&expanded(outside)),'cavity spill')
    inside=int((transparent&expanded(room)).sum())
    out=dest/'viscera.png'
    Image.fromarray(wrapped).save(out)
    with Image.open(out) as image:
        require(np.array_equal(np.asarray(image),wrapped),'roundtrip')
    (target.parent/'viscera.inc').write_text(
        ''.join('{%d,%d,%d,%d,%d,%d},\n'%row for row in rows),encoding='ascii')
    print('viscera',STAGE,'root room=16 origin',cx,cy,'connected HIT2 cells',int(active.sum()),
          'regions',len(rows),'room pixels',inside,'connected extension',int(present.sum())-inside,
          'visible',int(present.sum()),'outside hits=0, wrap checked')

if __name__=='__main__':
    os.umask(0o077)
    if len(sys.argv)!=3:raise SystemExit('usage: raid/viscera.py data assets')
    export(*map(Path,sys.argv[1:]))
