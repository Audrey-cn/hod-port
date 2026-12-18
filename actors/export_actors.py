"""Local OPD v950508 + 4bpp CSR + COL importer. Only reads loose game files."""
from pathlib import Path
import os, struct, sys
from functools import lru_cache
from PIL import Image

def check(condition, message):
    if not condition:
        raise ValueError(message)

def section(data, pos):
    offset,size=struct.unpack_from('>II',data,pos)
    check(0x50<=offset and 16<=size<=len(data)-offset, 'invalid OPD range')
    return data[offset:offset+size]

def asset(folder,name,extension):
    # Only simple filenames from the same directory as the OPD are allowed.
    stem=name.split('.')[0]
    check(stem and all(c in 'abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-' for c in stem), 'invalid asset name')
    key=(stem+'.'+extension).casefold()
    path,=[p for p in folder.iterdir() if p.name.casefold()==key and not p.is_symlink()]
    return path.read_bytes()

def label(data,pos):
    return data[pos+1:pos+1+data[pos]].decode('ascii')

def texture(data):
    w,h=struct.unpack_from('>HH',data,0x20)
    check(data[:2]==b'\x03t' and (w,h)==(128,128) and len(data)==0x230+w*h//2,'unsupported CSR')
    return Image.frombytes('P',(w,h),bytes(channel for packed in data[0x230:] for channel in (packed>>4,packed&15)))

def colorize(page,col,bank):
    start=0x20+bank*64
    check(start+64<=len(col), 'missing COL bank')
    # Stored as B,G,R,unused in 5-bit precision. Entry zero is transparent.
    rgba=[]
    for i in range(16):
        b,g,r,_=col[start+i*4:start+i*4+4]
        check(max(b,g,r)<32,'invalid COL color')
        rgba.extend((v<<3)|(v>>2) for v in (r,g,b))
        rgba.append(255 if i else 0)
    page=page.copy()
    page.putpalette(bytes(rgba),'RGBA')
    return page.convert('RGBA')

def frames(data):
    n,header,box,part=struct.unpack_from('>HBBB',data)
    check((header,box,part)==(45,8,22),'unknown OPD frame stride')
    pos=16
    result=[]
    for _ in range(n):
        ox,oy=struct.unpack_from('>hh',data,pos+33)
        num_box,num_part=struct.unpack_from('>HH',data,pos+39)
        pos+=header+num_box*box
        entries=[]
        for _ in range(num_part):
            x,y,i,u,v,w,h,bank,flip,tail=struct.unpack_from('>hh5HBB6s',data,pos)
            check(flip<=3 and not any(tail) and w and h and u+w<=128 and v+h<=128,'unsupported sprite part')
            entries.append((x-ox,y-oy,i,u,v,w,h,bank,flip))
            pos+=part
        result.append(entries)
    check(pos==len(data),'frame section not fully consumed')
    return result

def sequences(data):
    n,header,step=struct.unpack_from('>HBB',data)
    check((header,step)==(39,21),'unsupported OPD timeline stride')
    result=[]
    pos=16
    for _ in range(n):
        count=struct.unpack_from('>H',data,pos+33)[0]
        pos+=header
        sequence=[]
        for _ in range(count):
            frame,ticks=struct.unpack_from('>HH',data,pos)
            check(data[pos+4:pos+step]==bytes.fromhex('0000000000000100000001000000000000'),'nonidentity OPD key')
            sequence.append((frame,ticks))
            pos+=step
        result.append(sequence)
    check(pos==len(data),'timeline section not fully consumed')
    return result

def combine(items):
    """Stack layers from back to front in original pixel coordinates."""
    left=min(x for x,y,im in items)
    top=min(y for x,y,im in items)
    width=max(x+im.width for x,y,im in items)-left
    height=max(y+im.height for x,y,im in items)-top
    check(0<width<=512 and 0<height<=512,'unsupported composition size')
    out=Image.new('RGBA',(width,height))
    for x,y,im in items:
        out.alpha_composite(im,(x-left,y-top))
    return left,top,out

class Actor:
    def __init__(self,source):
        source=Path(source)
        data=source.read_bytes()
        check(data[:2]==b'\x03t' and struct.unpack_from('>I',data,32)[0]==len(data),'invalid OPD')
        colors=section(data,0x2c)
        self.col=asset(source.parent,label(colors,5),'col')
        pages=section(data,0x34)
        count,stride=struct.unpack_from('>HB',pages)
        check(len(pages)==16+count*stride,'bad OPD page table')
        self.pages=[texture(asset(source.parent,label(pages,16+i*stride),'csr')) for i in range(count)]
        self.frames=frames(section(data,0x3c))
        self.sequences=sequences(section(data,0x44))
        check(all(idx<len(self.frames) for seq in self.sequences for idx,_ in seq),'missing frame')

    @lru_cache(None)
    def page(self,i,bank):
        return colorize(self.pages[i],self.col,bank)

    @lru_cache(None)
    def render(self,idx,backwards=False):
        parts=[]
        for x,y,i,u,v,w,h,bank,flip in self.frames[idx]:
            im=self.page(i,bank).crop((u,v,u+w,v+h))
            if flip&2: im=im.transpose(Image.Transpose.FLIP_LEFT_RIGHT)
            if flip&1: im=im.transpose(Image.Transpose.FLIP_TOP_BOTTOM)
            parts.append((x,y,im))
        return combine(parts[::-1] if backwards else parts)

    def actions(self):
        return {i:[(n,self.render(k)) for k,n in seq if n] for i,seq in enumerate(self.sequences)}

def mirror(item):
    x,y,im=item
    return -x-im.width,y,im.transpose(Image.Transpose.FLIP_LEFT_RIGHT)

def overlay(actor,effect):
    """Union of two OPD timelines. Neither key durations nor frame rates are rescaled."""
    i=j=0
    a,b=actor[0][0],effect[0][0]
    merged=[]
    while i<len(actor):
        active=j<len(effect)
        dt=min(a,b) if active else a
        sprite=actor[i][1]
        if active:
            sprite=combine([sprite,effect[j][1]])
        merged.append((dt,sprite))
        a-=dt
        if a==0:
            i+=1
            if i<len(actor): a=actor[i][0]
        if active:
            b-=dt
            if b==0:
                j+=1
                if j<len(effect): b=effect[j][0]
    check(j==len(effect),'weapon timeline longer than attack')
    return merged

def write(out,name,actions):
    # Pixel-identical placements share an atlas rect. Leave one clear texel at each edge.
    rects={}
    placements=[]
    width=512
    x=y=1
    row_h=0
    rows=[]
    for action,steps in sorted(actions.items()):
        for duration,(dx,dy,im) in steps:
            check(duration>0,'empty duration')
            bounds=im.getbbox()
            if bounds is None:
                im=Image.new('RGBA',(1,1))
            else:
                dx+=bounds[0]
                dy+=bounds[1]
                im=im.crop(bounds)
            key=(im.size,im.tobytes())
            if key not in rects:
                w,h=im.size
                check(w+2<=width,'sprite exceeds atlas width')
                if x+w+1>width:
                    y+=row_h+2
                    x=1
                    row_h=0
                rects[key]=x,y,w,h
                placements.append((x,y,im))
                row_h=max(row_h,h)
                x+=w+2
            rows.append((action,duration,*rects[key],dx,dy))
    atlas=Image.new('RGBA',(min(width,max(u+im.width+1 for u,v,im in placements)),y+row_h+1))
    for u,v,im in placements: atlas.paste(im,(u,v))
    output=out/(name+'.png')
    atlas.save(output)
    desc=out/(name+'.txt')
    desc.write_text(''.join(' '.join(map(str,r))+'\n' for r in rows),encoding='ascii')
    print(name,atlas.size,'actions',len(actions),'steps',len(rows),'unique',len(placements))

def export(data,out):
    os.umask(0o077)
    out.mkdir(mode=0o700,parents=True,exist_ok=True)
    soma=Actor(data/'opd/player/soma/p_soma.opd')
    weapon=Actor(data/'opd/weapon/wp/p_wp00.opd')
    zombie=Actor(data/'opd/enemy/zombi/p_zombi.opd')
    candle=Actor(data/'gimmick/candle/dest00/p_dest00.opd')
    menu=Actor(data/'gimmick/menu00/p_hd_menu00.opd')
    actions=soma.actions()
    # Keep the original unarmed body actions. 114 is a convenience clip only.
    actions[114]=overlay(actions[14],weapon.actions()[0])
    write(out,'soma',actions)
    write(out,'zombi',{i:[(n,mirror(sprite)) for n,sprite in seq] for i,seq in zombie.actions().items()})
    import effects
    candle_actions=candle.actions()
    candle_actions[34]=effects.wall(data,Actor)
    candle_actions[35]=effects.light(data)
    write(out,'candle',candle_actions)
    menu_actions=menu.actions()
    menu_actions[6]=[(1,menu.render(0))]
    menu_actions[7],menu_actions[8]=effects.rings(data)
    write(out,'menuSwitch',menu_actions)

if __name__=='__main__':
    if len(sys.argv)!=3:
        raise SystemExit('usage: export_actors.py GAME_DATA/data PRIVATE_OUTPUT')
    export(Path(sys.argv[1]),Path(sys.argv[2]))
