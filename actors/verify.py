"""Independent scalar OPD pixel comparison against the emitted PNG+TXT interface."""
from pathlib import Path
from collections import Counter,defaultdict
from functools import lru_cache
import struct,sys
from PIL import Image
from export_more import FOOT,SOURCES

BASE={
    'soma':'opd/player/soma/p_soma.opd',
    'zombi':'opd/enemy/zombi/p_zombi.opd',
    'candle':'gimmick/candle/dest00/p_dest00.opd',
    'menuSwitch':'gimmick/menu00/p_hd_menu00.opd',
}

def u16(data,i): return int.from_bytes(data[i:i+2],'big')
def signed(data,i): return int.from_bytes(data[i:i+2],'big',signed=True)
def u32(data,i): return int.from_bytes(data[i:i+4],'big')
def label(data,i):return data[i+1:i+1+data[i]].decode('ascii').split('.')[0].lower()
def pixelcolor(t,bits=5):
    b,g,r=t[:3]
    if bits==6:return tuple(v*4+v//16 for v in (r,g,b))+(255,)
    return tuple(v*8+v//4 for v in (r,g,b))+(255,)

class Scalar:
    def __init__(self,p):
        f=self.f=p.read_bytes()
        source={q.name.lower():q for q in p.parent.iterdir()}
        self.col=source[label(f,u32(f,44)+5)+'.col'].read_bytes()
        page=u32(f,52)
        self.pages=[source[label(f,page+16+38*i)+'.csr'].read_bytes() for i in range(u16(f,page))]
        pos=u32(f,60)
        frames=u16(f,pos)
        pos+=16
        self.parts=[]
        self.rects=[]
        for _ in range(frames):
            ox,oy=signed(f,pos+33),signed(f,pos+35)
            nb,nq=u16(f,pos+39),u16(f,pos+41)
            pos+=45
            self.rects.append([struct.unpack_from('>4h',f,pos+j*8) for j in range(nb)])
            pos+=8*nb
            parts=[]
            for _ in range(nq):
                x,y=signed(f,pos)-ox,signed(f,pos+2)-oy
                page,u,v,w,h=[u16(f,pos+j) for j in range(4,14,2)]
                parts.append((x,y,page,u,v,w,h,f[pos+14],f[pos+15]))
                pos+=22
            self.parts.append(parts)
        assert pos==u32(f,68)
        n=u16(f,pos)
        pos+=16
        self.actions={}
        for action in range(n):
            k=u16(f,pos+33)
            pos+=39
            self.actions[action]=[(u16(f,pos+j*21),u16(f,pos+j*21+2)) for j in range(k)]
            pos+=21*k
        assert pos==len(f)

    @lru_cache(None)
    def pixels(self,frame):
        pixels={}
        for x,y,page,u,v,w,h,pal,flips in self.parts[frame]:
            raw=self.pages[page]
            for dy in range(h):
                for dx in range(w):
                    px=u+dx
                    pair=raw[560+(v+dy)*64+px//2]
                    idx=pair%16 if px%2 else pair//16
                    if not idx:continue
                    r=x+(w-dx-1 if flips&2 else dx)
                    s=y+(h-dy-1 if flips&1 else dy)
                    col=32+64*pal+4*idx
                    pixels[r,s]=pixelcolor(self.col[col:col+4],7-self.col[31])
        return pixels

def to_ticks(parts):
    return [k for k,d in parts for i in range(d)]

def validate(name,s,assets,weapon,data):
    im=Image.open(assets/(name+'.png'))
    assert im.mode=='RGBA'
    desc=defaultdict(list)
    for line in (assets/(name+'.txt')).read_text('ascii').splitlines():
        row=list(map(int,line.split()))
        act,dt,u,v,w,h,x,y=row
        assert 1<=dt and 1<=u<=im.width-w and 1<=v<=im.height-h
        desc[act].append((dt,u,v,w,h,x,y))
    actions=dict(s.actions)
    if name=='menuSwitch':
        actions[6]=[(0,1)]
        for layer in (7,8):
            effect=desc.pop(layer)
            assert len(effect)==180 and all(item[0]==1 for item in effect)
            assert len(set(effect))>=170
            for dt,u,v,w,h,dx,dy in effect:
                assert -28<=dx<=0<=dx+w<=28 and -28<=dy<=0<=dy+h<=28
                assert im.crop((u,v,u+w,v+h)).getbbox()
        strip=(data/'gimmick/menu00/hd_menuwords.dds').read_bytes()[128:]
        assert len(strip)==4096 and sum(1 for a in strip[::4] if a>=128)==258
        print('menuSwitch animated overlay PASS 180 ticks for each depth layer')
    if name=='candle':
        candle=Scalar(data/'opd/common/p_com00.opd')
        actions[34]=candle.actions[34]
        assert actions[34]==[(219,4),(220,4),(221,4),(222,4)]
        light=desc.pop(35)
        assert len(light)==1
        dt,u,v,w,h,x,y=light[0]
        tex=im.crop((u,v,u+w,v+h))
        raw=(data/'gimmick/candle/candle_light.dds').read_bytes()[128:]
        pixels={(i%64-32,i//64-36):round(164*a*a/65025) for i,a in enumerate(raw[::4]) if round(164*a*a/65025)}
        result={(x+i%w,y+i//w):a for i,a in enumerate(tex.getchannel('A').getdata()) if a}
        assert pixels==result
        print('candle DDS attenuation PASS 4096 samples')
    if name=='soma': actions[114]=actions[14]
    if name=='ya_skl': actions[6]=[(20,1)]
    if name=='amala': actions[7]=[(16,1)]
    assert set(desc)==set(actions)
    count=ticks=0
    offset,free=FOOT.get(name,(0,()))
    for act,parts in actions.items():
        original=to_ticks(parts)
        if (name,act)!=('soma',114):
            assert [v[0] for v in desc[act]]==[n for k,n in parts if n]
        pos=0
        for n,u,v,w,h,x,y in desc[act]:
            px=(candle if name=='candle' and act==34 else s).pixels(original[pos])
            assert len(set(original[pos:pos+n]))==1
            if (name,act)==('soma',114):
                fx=to_ticks(weapon.actions[0])
                if pos<len(fx):
                    assert pos+n<=len(fx) and len(set(fx[pos:pos+n]))==1
                    px={**px,**weapon.pixels(fx[pos])}
            if name in SOURCES or name=='zombi':
                px={(-1-xx,yy-(0 if act in free else offset)):color for (xx,yy),color in px.items()}
            tile=im.crop((u,v,u+w,v+h))
            visual={(x+idx%w,y+idx//w):rgba for idx,rgba in enumerate(tile.getdata()) if rgba[3]}
            assert visual==px,(name,act,pos)
            count+=1;pos+=n;ticks+=n
        assert pos==len(original)
    print(name,'PASS','actions',len(actions),'steps',count,'ticks',ticks)
    return Counter(actions=len(actions),steps=count,ticks=ticks)

def main(data,assets):
    if not __debug__:raise RuntimeError('enable assertions')
    weapon=Scalar(data/'opd/weapon/wp/p_wp00.opd')
    assert weapon.rects==[[],[],[(1,-40,48,8)],[(2,-40,48,8)],[(17,-38,32,8)],[(12,-36,32,8)],[(8,-35,8,8)],[(8,-35,8,8)]]
    paths={**BASE,**{k:'opd/'+p for k,p in SOURCES.items()}}
    totals=Counter()
    for name,path in paths.items():
        totals+=validate(name,Scalar(data/path),assets,weapon,data)
    print('source stages',len(paths),'atlases',dict(totals))
    totals+=Counter(actions=3,steps=361,ticks=361)
    print('including light and ring overlays',dict(totals))
if __name__=='__main__':main(Path(sys.argv[1]),Path(sys.argv[2]))
