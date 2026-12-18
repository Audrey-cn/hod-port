"""Import the original gauge layers, OPD/CSR HP digits and timer DDS into one atlas."""
import argparse
from hashlib import sha256
import io
from pathlib import Path
import struct

from PIL import Image


def surface(path, dimensions, encoding):
    raw = path.read_bytes()
    w,h = dimensions
    if raw[:4] != b'DDS ' or struct.unpack_from('<II',raw,12) != (h,w):
        raise ValueError('Unexpected dimensions in '+path.name)
    fmt = struct.unpack_from('<I4s5I',raw,80)
    if encoding == 'DXT3':
        if fmt[:2] != (4,b'DXT3') or len(raw)!=128+w*h:
            raise ValueError('Expected DXT3 data')
        little = bytearray(raw)
        little[128::2],little[129::2] = raw[129::2],raw[128::2]
        with Image.open(io.BytesIO(little)) as source:
            return source.convert('RGBA')
    if encoding == 'ARGB':
        if fmt[2:] != (32,0xff0000,0xff00,0xff,0xff000000) or len(raw)!=128+4*w*h:
            raise ValueError('Expected ARGB data')
        return Image.frombytes('RGBA',dimensions,raw[128:],'raw','ARGB')
    if fmt[2:] != (16,0x7c00,0x3e0,31,0x8000) or len(raw)!=128+2*w*h:
        raise ValueError('Expected A1R5G5B5 data')
    expand = [(i<<3)|(i>>2) for i in range(32)]
    output = bytearray()
    for (c,) in struct.iter_unpack('>H',raw[128:]):
        output.extend((expand[c>>10&31],expand[c>>5&31],expand[c&31],255*(c>>15)))
    return Image.frombytes('RGBA', dimensions, bytes(output))


def digits(root):
    opd = (root/'p_hd_hpfont0.opd').read_bytes()
    col = (root/'c_hd_hpfont0.col').read_bytes()
    csr = (root/'f_hd_hpfont0.csr').read_bytes()
    if (opd[:8] != b'\x03t950508' or len(opd) != struct.unpack_from('>I',opd,32)[0] or
            struct.unpack_from('>HH',csr,32)!=(128,128) or len(csr)!=0x230+8192 or
            col[:2]!=b'\x03t' or col[8]!=6):
        raise ValueError('Unsupported HP font')
    offset = struct.unpack_from('>I', opd, 0x3c)[0]
    if struct.unpack_from('>HBBB',opd,offset) != (20,45,8,22):
        raise ValueError('Unexpected OPD frame structure')
    # These first ten frames are exactly the production anchors used in hud.inc.
    p = offset+16
    for digit in range(10):
        if (struct.unpack_from('>HH',opd,p+39)!=(0,1) or
            struct.unpack_from('>hh5HBB',opd,p+45)!=(-8,-24,0,16*(digit%8),24*(digit//8),16,24,0,0)):
            raise ValueError('Unexpected glyph frame '+str(digit))
        p += 45+22
    colors = []
    for i,(b,g,r,_) in enumerate(struct.iter_unpack('4B', col[32:96])):
        if max(b,g,r)>63:
            raise ValueError('Expected six-bit color channels')
        colors.extend((v<<2)|(v>>4) for v in (r,g,b))
        colors.append(255 if i else 0)
    packed = bytes(n for q in csr[0x230:] for n in (q>>4,q&15))
    page = Image.frombytes('P',(128,128),packed)
    page.putpalette(bytes(colors),'RGBA')
    return page.convert('RGBA')


def export(data, target):
    source = data/'menu'
    atlas = Image.new('RGBA',(768,512))
    for name,size,kind,xy in [
            ('ui_hpgage0',(496,192),'1555',(0,0)),
            ('g_face00',(144,144),'ARGB',(0,200)),
            ('ui_hpgage10',(176,128),'ARGB',(152,200)),
            ('game_ui0',(256,512),'DXT3',(512,0))]:
        layer = surface(source/(name+'.dds'),size,kind)
        atlas.paste(layer,xy)
        print(name,kind,*xy,*size)
    atlas.paste(digits(data/'opd/surface'),(336,200))
    # Original gauge sockets span 208 by 12 pixels. The two variable fills are
    # procedural gradients. Use one eight-texel-wide strip per color for batching.
    for x,top,bottom in [(0,(238,20,4),(119,20,11)),(16,(22,232,4),(19,82,51))]:
        for y in range(12):
            rgba = tuple(round((a*(11-y)+b*y)/11) for a,b in zip(top,bottom))+(255,)
            atlas.paste(rgba,(x,360+y,x+8,361+y))
    target.mkdir(mode=0o700,parents=True,exist_ok=True)
    output = target/'hud19.png'
    atlas.save(output)
    with Image.open(output) as check:
        if check.tobytes()!=atlas.tobytes():
            raise ValueError('Atlas roundtrip failed')
    print('hud19',*atlas.size,sha256(atlas.tobytes()).hexdigest())


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('data',type=Path)
    parser.add_argument('target',type=Path)
    args = parser.parse_args()
    export(args.data,args.target)
