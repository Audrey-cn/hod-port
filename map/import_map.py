"""Decode the original Xbox chapter back/front surfaces. No screen captures.

The DDS header is little endian. Payload ARGB words are serialized most
significant byte first. Both levels are linear, with no pitch padding.
"""
from __future__ import annotations
import struct
from PIL import Image

def decode(dds: bytes, mip: int=0) -> Image.Image:
    if mip not in (0,1):raise ValueError("Expected base level 0 or reduced level 1")
    if len(dds)<128 or dds[:4]!=b'DDS ':raise ValueError('Expected DDS')
    size,flags,h,w,pitch,depth,n=struct.unpack_from('<7I',dds,4)
    field=struct.unpack_from('<8I',dds,76)
    if (size,flags,w,h,pitch,depth,n)!=(124,0x21007,4320,2432,0,0,2):
        raise ValueError('Unrecognized stage format')
    if field!=(32,0x41,0,32,0xff0000,0xff00,0xff,0xff000000):
        raise ValueError('Unrecognized pixel format')
    if len(dds)!=128+5*w*h:raise ValueError('Incorrect mip payload size')
    start=128+(4*w*h if mip else 0)
    dims=(w>>mip,h>>mip)
    return Image.frombytes('RGBA',dims,dds[start:start+4*dims[0]*dims[1]],'raw','ARGB',0,1)
