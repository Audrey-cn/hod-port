"""Private Stage 1 FX derived from common OPD and the two original DDS textures."""
from math import atan2,cos,sin,hypot,tau
from PIL import Image,ImageFilter
import struct


def dds(path,size):
    # Raw A8R8G8B8 bytes in Xbox order. DDS masks describe a little-endian
    # desktop layout, which would turn these aqua glyphs pink.
    raw=path.read_bytes()
    w,h=size
    if (raw[:4]!=b'DDS ' or len(raw)!=128+4*w*h or
        struct.unpack_from('<II',raw,12)!=(h,w) or
        struct.unpack_from('<I',raw,88)[0]!=32):
        raise ValueError('unsupported effect texture')
    return Image.frombytes('RGBA',size,raw[128:],'raw','ARGB')


def wall(data,actor):
    # OPD side-table colors are BGR6 for the shared effects library.
    a=actor(data/'opd/common/p_com00.opd')
    if a.col[31]!=1 or a.sequences[34]!=[(219,4),(220,4),(221,4),(222,4)]:
        raise ValueError('unknown wall candle revision')
    source=a.col
    row=source[32+13*64:32+14*64]
    colors=[]
    for i in range(16):
        b,g,r,_=row[i*4:i*4+4]
        if max(b,g,r)>63:raise ValueError('invalid BGR6 entry')
        colors.extend((v<<2)|(v>>4) for v in (r,g,b))
        colors.append(255 if i else 0)
    page=a.pages[4].copy()
    page.putpalette(bytes(colors),'RGBA')
    page=page.convert('RGBA')
    frames=[]
    for key,ticks in a.sequences[34]:
        im=Image.new('RGBA',(17,23))
        for x,y,i,u,v,w,h,bank,flip in a.frames[key]:
            if (i,bank,flip)!=(4,13,0): raise ValueError('unexpected wall candle part')
            im.alpha_composite(page.crop((u,v,u+w,v+h)),(9+x,12+y))
        frames.append((ticks,(-9,-12,im)))
    return frames


def light(data):
    # The source falloff is linear in both RGB and A. Convert to a warm
    # premultiplied-compatible layer for the renderer's source-over pass.
    tex=dds(data/'gimmick/candle/candle_light.dds',(64,64))
    out=Image.new('RGBA',tex.size,(255,208,116,0))
    out.putalpha(tex.getchannel('A').point([round(164*(v/255)**2) for v in range(256)]))
    return [(1,(-32,-36,out))]


def rings(data):
    # The DDS is the actual text strip. OPD does not include the runtime
    # transform. Project two animated elliptical strips into the existing
    # front/back sprite passes, preserving the local source pixel grid.
    texture=dds(data/'gimmick/menu00/hd_menuwords.dds',(128,8)).load()
    cycle=180
    rear,front=[],[]
    for tick in range(cycle):
        phase=tau*tick/cycle
        layers=[Image.new('RGBA',(56,56)),Image.new('RGBA',(56,56))]
        for i,(radius,tilt,roll) in enumerate((
                (23,phase+.25,-.47+.64*sin(phase)),
                (17,phase+1.38,-.44-.78*sin(phase)))):
            ratio=cos(tilt)
            minor=max(4.0,radius*abs(ratio))
            direction=-1 if ratio<0 else 1
            scroll=(tick*128*(1 if i==0 else -1))//cycle
            co,si=cos(roll),sin(roll)
            pixels=[l.load() for l in layers]
            for row in range(1,55):
                for col in range(1,55):
                    dx,dy=col-27.5,row-27.5
                    # Inverse orthographic projection. Keep a readable
                    # band at the two edge-on moments in each revolution.
                    u=dx*co+dy*si
                    v=(-dx*si+dy*co)*direction
                    if (u/(radius+4))**2+(v/(minor+4))**2>1:continue
                    if (u/(radius-4))**2+(v/max(.01,minor-4))**2<1:continue
                    angle=atan2(v/minor,u/radius)
                    ca,sa=cos(angle),sin(angle)
                    distance=hypot(u,v)-hypot(radius*ca,minor*sa)
                    tr=int(4-distance)
                    if not 0<=tr<8:continue
                    r,g,b,a=texture[(round(angle*128/tau)+scroll)%128,tr]
                    if a<8:continue
                    z=-sa*sin(tilt)+.36*ca*cos(tilt)
                    side=int(z>=0)
                    alpha=min(255,round(a*(.72+.28*min(1,abs(z))))) if side else round(a*.48)
                    pixels[side][col,row]=(r,g,b,alpha)
        for steps,layer in zip((rear,front),layers):
            halo=Image.new('RGBA',layer.size,(48,245,255,0))
            halo.putalpha(layer.getchannel('A').filter(ImageFilter.GaussianBlur(1.05)).point([v//2 for v in range(256)]))
            halo.alpha_composite(layer)
            steps.append((1,(-28,-28,halo)))
    return rear,front
