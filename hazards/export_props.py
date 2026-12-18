"""Pack chapter actors from the local OPD/CSR/COL and DDS archives."""
import sys,os
from pathlib import Path
root=Path(__file__).resolve().parents[1]
sys.path[:0]=[str(root),str(root/'actors'),str(root/'hud'),str(root/'map')]
from combat import Common
from export_more import Enemy,write
from export_hud import surface

class Prop(Enemy):
    page=Common.page

def export(data,out):
    d=data/'gimmick'
    sprites={}
    def take(source,offset):
        a=Prop(d/source)
        for i,clip in a.actions().items():
            if clip:sprites[offset+i]=clip
    for variant,bank in enumerate(range(6)):
        a=Prop(d/'coffer/p_coffer00.opd')
        off=4 if variant else 0
        for frame in a.frames:
            for i,f in enumerate(frame):
                if f[7]==(1 if variant else 0):frame[i]=(*f[:7],bank,f[8])
        for step in [0,1,3]:
            sprites[variant*4+step]=[(t,a.render(k)) for k,t in a.sequences[off+step] if t]
    switch=Prop(d/'switch/p_hd_sw00.opd')
    for i in range(6):sprites[24+i]=[(1,switch.render(i))]
    sprites[30]=[(1,Prop(d/'bell/p_bell00.opd').render(0))]
    sprites[31]=[(1,(-51,-87,surface(d/'wmirror00/wmirror00_00.dds',(102,87),'A1R5G5B5')))]
    common=Common(data/'opd/common/p_com00.opd')
    for i,key in enumerate([47,48,39,35]):
        sprites[32+i]=[(t,common.render(k)) for k,t in common.sequences[key] if t]
    from map.export_map import decode_blocks
    import struct
    shutter=bytearray((d/'shutter/shutter_boss.dds').read_bytes())
    if struct.unpack_from('<4I',shutter,8)!=(0x81007,64,16,512):raise ValueError('unexpected shutter layout')
    # This exporter writes the optional DDSD_LINEARSIZE fields.
    struct.pack_into('<I',shutter,8,0x1007)
    struct.pack_into('<I',shutter,20,0)
    sprites[36]=[(1,(0,0,decode_blocks(bytes(shutter),16,64,b'DXT1')))]
    sprites[37]=[(1,(0,0,surface(d/'shutter/shutter0.dds',(64,192),'ARGB')))]

    take('gearobj/p_gear01.opd',40)
    take('furiko/p_furiko.opd',64)
    take('fire00/p_hd_fire00.opd',72)
    take('rotatd/p_rotatd.opd',80)
    take('gear0/p_lgear0.opd',84)
    # R6: Rock projectile (paobj action 0 flame) and +SearchLight fixture /
    # beam textures from the original game-data trees, ids 85..90.
    wisp=Prop(d/'paobj/p_paobj0.opd')
    sprites[85]=[(t,wisp.render(k)) for k,t in wisp.sequences[0] if t]
    search=Prop(d/'search00/p_hd_search00.opd')
    for i in range(3):
        sprites[86+i]=[(t,search.render(k)) for k,t in search.sequences[i] if t]
    sprites[89]=[(1,(0,0,surface(d/'search00/hd_search00_00.dds',(96,1280),'DXT3')))]
    sprites[90]=[(1,(0,0,surface(d/'search00/hd_search00_01.dds',(128,128),'ARGB')))]
    write(out,'mechanisms',sprites)
if __name__=='__main__':
    os.umask(0o077)
    export(Path(sys.argv[1]),Path(sys.argv[2]))
