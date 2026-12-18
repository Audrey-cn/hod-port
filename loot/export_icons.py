"""Read the local OPD companion DDS. Keep original row-major item indices."""
from pathlib import Path
import os
import struct
import sys
from PIL import Image

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'actors'))
from export_actors import check,write

def icons(raw):
    check(raw[:4]==b'DDS ' and len(raw)==128+256*128*2,'unexpected item texture')
    check(struct.unpack_from('<III',raw,12)==(128,256,65536),'unexpected icon page size')
    check(struct.unpack_from('<8I',raw,76)==(32,65,0,16,0x7c00,0x03e0,0x1f,0x8000),
          'expected A1R5G5B5 icon texture')
    # The DDS header is little endian, while pixel words are big endian.
    lut=[(i<<3)|(i>>2) for i in range(32)]
    page=Image.new('RGBA',(256,128))
    page.putdata([(lut[(w>>10)&31],lut[(w>>5)&31],lut[w&31],255) if w&0x8000
                   else (0,0,0,0) for w, in struct.iter_unpack('>H',raw[128:])])
    actions={}
    for index in range(128):
        x,y=index%16*16,index//16*16
        tile=page.crop((x,y,x+16,y+16))
        if tile.getbbox():
            actions[index]=[(1,(-8,-16,tile))]
    check({55,21,8,31}<=set(actions),'missing chapter one icons')
    return actions

def export(data,out):
    os.umask(0o077)
    actions=icons((data/'gimmick/icon/icon00_item.dds').read_bytes())
    out.mkdir(mode=0o700,parents=True,exist_ok=True)
    write(out,'item',actions)

if __name__=='__main__':
    if len(sys.argv)!=3:raise SystemExit('usage: export_icons.py GAME_DATA/data PRIVATE_OUTPUT')
    export(Path(sys.argv[1]),Path(sys.argv[2]))
