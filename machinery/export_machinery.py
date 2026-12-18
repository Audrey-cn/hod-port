"""Build the local Chapter 1 machinery atlas using original 6-bit COL pages."""
from pathlib import Path
import os
import sys
from PIL import Image

sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from hazards.export_props import Prop,write


def export(data,out):
    os.umask(0o077)
    d=data/'gimmick'
    bridge=Prop(d/'bridge/p_bridge.opd')
    lift=Prop(d/'elev0/p_hd_elev0.opd')
    water=Prop(d/'sluice/p_hd_sluice0.opd')
    if (len(bridge.frames),len(lift.frames),len(water.frames))!=(12,8,132):
        raise ValueError('unexpected chapter machinery OPD')
    sprites={i:[(1,bridge.render(i))] for i in (0,1,2,3,4)}
    for i in (1,2,3,4):
        sprites[12+i]=[(1,lift.render(i))]
    sprites[18]=lift.actions()[1]
    # OPD frame 6 repeats this 8x16 rope tile below the lift.
    x,y,page,u,v,w,h,bank,flip=lift.frames[6][0]
    if (x,y,w,h,flip)!=(-4,142,8,16,0):
        raise ValueError('unexpected elevator rope')
    strip=lift.page(page,bank).crop((u,v,u+w,v+h))
    sprites[19]=[(1,(-4,0,strip))]
    for i,seq in water.actions().items():
        if seq:sprites[20+i]=seq
    for i in range(2):
        sprites[31+i]=[(1,water.render(50+i))]
    # sub_823B5DB0 passes packed 0x0044804c to the water rectangle renderer.
    # Keep this tint in the same texture as the two animated water lines.
    for i,width in enumerate((288,416)):
        sprites[33+i]=[(1,(0,0,Image.new('RGBA',(width,8),(0,68,128,76))))]
    out.mkdir(mode=0o700,parents=True,exist_ok=True)
    write(out,'machinery',sprites)


if __name__=='__main__':
    if len(sys.argv)!=3:raise SystemExit('usage: export_machinery.py DATA_DIR PRIVATE_OUTPUT')
    export(Path(sys.argv[1]),Path(sys.argv[2]))
