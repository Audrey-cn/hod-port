"""Offline original art import, for the first stage of the pinned title only."""
from __future__ import annotations
from pathlib import Path
from PIL import Image
from import_map import decode
from hashlib import sha256
import argparse
import io
import json
import struct
import zlib


def read_surface(data:Path,name:str) -> bytes:
    if name not in ('bg','fg'):raise ValueError(name)
    key='stage00_00_'+name
    raw=(data/'arc'/(key+'.arc')).read_bytes()
    if len(raw)<64 or struct.unpack_from('>4I',raw)!=(0x19751120,1,1,0):
        raise ValueError('expected single-stage ARC')
    filename,off,size,count=struct.unpack_from('>4I',raw,16)
    if filename!=32 or off!=64 or size!=52531328 or not 0<count<=len(raw)-off:
        raise ValueError('invalid table')
    if raw[filename:off].split(b'\0',1)[0]!=('data/stage/'+key+'.dds').encode():
        raise ValueError('unexpected file')
    d=zlib.decompressobj()
    payload=d.decompress(raw[off:off+count],size+1)
    if len(payload)!=size or not d.eof or d.unused_data or d.unconsumed_tail:
        raise ValueError('invalid compressed payload')
    return payload


def decode_blocks(dds:bytes,w:int,h:int,fourcc:bytes) -> Image.Image:
    step={b'DXT1':8,b'DXT3':16}[fourcc]
    if len(dds)!=128+w*h*step//16 or dds[:4]!=b'DDS ' or struct.unpack_from('<7I',dds,4)!=(124,0x1007,h,w,0,0,0):
        raise ValueError('unknown block layout')
    if struct.unpack_from('<II4s',dds,76)!=(32,4,fourcc):
        raise ValueError('unknown block format')
    # The DDS header has little-endian fields. Xenos stores every 16-bit
    # word of the BC stream big-endian, including selector bits and alpha.
    raw=bytearray(dds)
    raw[128::2],raw[129::2]=dds[129::2],dds[128::2]
    with Image.open(io.BytesIO(raw)) as im:return im.convert('RGBA')


def export(data:Path,target:Path) -> dict:
    target.mkdir(parents=True,exist_ok=True)
    report={'width':4320,'height':2432,'origin':[0,0],
            'near':[80,2072,640,360],'images':{}}
    def save(name,im):
        dest=target/(name+'.png')
        im.save(dest,format='PNG',compress_level=2)
        digest=sha256(im.tobytes()).hexdigest()
        with Image.open(dest) as check:
            if check.mode!='RGBA' or check.size!=im.size or digest!=sha256(check.tobytes()).hexdigest():
                raise ValueError('image mismatch')
        report['images'][dest.name]={'size':im.size,'rgba_sha256':digest}
        print(name,*im.size,digest,flush=True)
    for key in ('bg','fg'):
        save(key,decode(read_surface(data,key)))
    save('far',decode_blocks((data/'stage/stage00_00_far.dds').read_bytes(),3968,2432,b'DXT1'))
    for index in range(3):
        key='cloud%02d'%index
        save(key,decode_blocks((data/'gimmick/cloud'/(key+'.dds')).read_bytes(),128,128,b'DXT3'))
    (target/'stage00_00.json').write_text(json.dumps(report,indent=2)+'\n')
    return report


if __name__=='__main__':
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('data',type=Path)
    ap.add_argument('target',type=Path)
    o=ap.parse_args()
    export(o.data,o.target)
