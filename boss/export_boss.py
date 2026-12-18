"""Import the local Fafni animation rig, attack contacts and tower platform."""
from pathlib import Path
import os
import struct
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / 'actors'))
from export_more import Enemy, check, write
from ambient_data import enemies


def initializer(row):
    return '{' + ','.join(map(str, row)) + '}'


def rig(blob, frame_count, guard=False):
    # This importer targets the Chapter 1 JNT2 revision. Validate references
    # before generating a single unchecked index for the runtime.
    name = b'p_troop.opd' if guard else b'p_fafni_00.opd'
    check(len(blob) >= 48 and blob.startswith(bytes([1,35,len(name)]) + name), 'wrong rig or OPD')
    bones, hidden, shown, contacts, poses, clips = struct.unpack_from('>5BH', blob, 38)
    check((bones,hidden,shown,contacts,poses,clips) == ((25,9,16,13,34,7) if guard else (20,8,12,7,159,52)), 'unexpected rig')
    pos = 48

    def read(fmt):
        nonlocal pos
        check(pos + struct.calcsize(fmt) <= len(blob), 'truncated rig')
        row = struct.unpack_from(fmt, blob, pos)
        pos += struct.calcsize(fmt)
        return row

    lines = []

    def table(kind, name, values):
        lines.append('constexpr ' + kind + ' ' + name + '[]={\n' + ',\n'.join(values) + '\n};')

    joints = []
    for i in range(bones):
        parent, frame, flags, pad = read('>4B')
        check((parent == 255 if i == 0 else parent < i) and flags < 8 and (pad == 0 or (guard and pad == 3)),
              'invalid joint topology')
        check(frame == 255 if flags & 4 else frame < frame_count, 'invalid joint sprite')
        joints.append((parent,frame,flags))
    table('Joint','joints',map(initializer,joints))

    keys = []
    for _ in range(poses):
        dx, dy = read('>bb')
        nodes = [read('>hBB') for _ in joints]
        check(all(frame == 255 or frame < frame_count for _,_,frame in nodes), 'bad pose sprite')
        keys.append(initializer([dx, dy, initializer(map(initializer,nodes))]))
    table('Pose','poses',keys)

    areas = []
    for _ in range(contacts):
        angle, distance, width, height, joint, mask, pad = read('>h6B')
        check(width and height and joint < bones and (mask == 3 or (guard and mask == 1)) and pad == 0, 'invalid contact')
        areas.append(initializer((angle,distance,width,height,joint) + ((mask,) if guard else ())))
    table('Contact','contacts',areas)
    order = read('>' + str(shown) + 'B')
    check(sorted(order) == [i for i,(_,_,flag) in enumerate(joints) if flag < 4], 'draw order')
    table('unsigned char','drawOrder',map(str,order))

    timelines = []
    keys = []
    for _ in range(clips):
        count, = read('B')
        check(count > 0, 'empty clip')
        first = len(keys)
        end = 0
        for _ in range(count):
            index, duration, ease = read('3B')
            check(index < poses and duration and ease <= (3 if guard else 2), 'invalid pose transition')
            end += duration
            keys.append(initializer((index,duration,ease)))
        timelines.append(initializer((first,count,end)))
    table('Key','keys',keys)
    table('Clip','clips',timelines)
    check(pos == len(blob), 'extra rig data')
    return '\n'.join(lines) + '\n'


def export(data, out):
    os.umask(0o077)
    root = data / 'opd/boss/fafni'
    actor = Enemy(root / 'p_fafni_00.opd')
    check(len(actor.frames) == 63 and len(actor.sequences) == 3, 'unexpected boss OPD')
    life = enemies(data)['fafni']
    check(0 < life <= 100000, 'bad boss HP')
    cpp = f'constexpr int health = {life};\n'
    cpp += rig((root / 'j_fafni.jnt2').read_bytes(), len(actor.frames))
    platform = Enemy(data / 'gimmick/gyuka0/p_hd_gyuka.opd').render(0)
    check(platform[:2] == (0,0) and platform[2].size == (448,16), 'unexpected floor extent')
    actions = actor.actions()   # 0,2 turn in place, 1 animated projectile
    actions[3] = [(1,platform)]
    # Raw OPD keys share atlas pixels with the original OPD timelines. The
    # skeleton composes these at run time, in their original left-facing space.
    for i in range(len(actor.frames)):
        actions[10+i] = [(1,actor.render(i))]
    out.mkdir(mode=0o700,parents=True,exist_ok=True)
    write(out,'boss20',actions)
    private = HERE / 'private'
    private.mkdir(mode=0o700,exist_ok=True)
    (private / 'boss_data.inc').write_text(cpp,encoding='ascii')


if __name__ == '__main__':
    if len(sys.argv) != 3:
        raise SystemExit('usage: export_boss.py GAME_DATA/data PRIVATE_OUTPUT')
    export(Path(sys.argv[1]),Path(sys.argv[2]))
