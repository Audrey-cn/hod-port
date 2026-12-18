"""Import the supplied stage moving-floor frames without changing orientation."""
from pathlib import Path
import os
import struct
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent.parent/'actors'))
from export_more import Enemy, check, section, write


def export(data, out):
    os.umask(0o077)
    out.mkdir(mode=0o700, parents=True, exist_ok=True)
    src=data/'gimmick/movef00/p_movef00.opd'
    actor=Enemy(src)
    # Check all six material extents against the original OPD hitboxes.
    frames=section(src.read_bytes(),0x3c)
    total,stride,box,part=struct.unpack_from('>HBBB',frames)
    pos=16
    boxes=[]
    for _ in range(total):
        count,parts=struct.unpack_from('>HH',frames,pos+39)
        check(count==1,'expected a single moving-floor collision box')
        boxes.append(struct.unpack_from('>hhhh',frames,pos+stride))
        pos+=stride+count*box+parts*part
    check(len(actor.sequences)==6 and pos==len(frames),'unknown moving-floor version')
    for action,half in enumerate((16,24,16,24,24,16)):
        for frame,_ in actor.sequences[action]:
            check(boxes[frame]==(-half,0,half*2,8 if action in (2,5) else 16),'unexpected platform extent')
    write(out,'moveFloor',actor.actions())


if __name__=='__main__':
    if len(sys.argv)!=3:
        raise SystemExit('usage: export_floors.py GAME_DATA/data PRIVATE_OUTPUT')
    export(Path(sys.argv[1]),Path(sys.argv[2]))
