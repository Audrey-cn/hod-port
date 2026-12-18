"""Validate and compile the user's guard, provisions and cross-stage object data."""
import struct, sys
from pathlib import Path
here = Path(__file__).resolve().parent
root = here.parent
sys.path[:0] = [str(root), str(root / 'actors')]
from boss.export_boss import rig
from actors.export_more import Enemy, check, write
from actors.ambient_data import enemies
from hazards.export_props import Prop

def placed(path):
    raw=path.read_bytes()
    check(raw[:4]==b'SSD*' and len(raw)>=64, 'invalid SET')
    cursor,size=struct.unpack_from('>II',raw,16)
    end=cursor+size
    check(64<=cursor<=end<=len(raw), 'out-of-range SET')
    while cursor<end:
        check(cursor+32<=end, 'short SET header')
        n=struct.unpack_from('>H',raw,cursor)[0]&0x3fff
        name=raw[cursor+6:cursor+32].split(b'\0')[0]
        cursor+=32
        check(cursor+n<=end, 'short SET payload')
        yield name,raw[cursor:cursor+n]
        cursor+=n

def provisions(data,dlc):
    catalog={}
    packs=sorted(dlc.glob('*stagepackEN/data'))
    for path in [data/'player/useset.dat', *[f for pack in packs for f in pack.glob('item/useset_dlc*.dat')]]:
        raw=path.read_bytes()
        magic,version,count,first=struct.unpack_from('>4sIII',raw)
        check(magic==b'USEI' and version==1 and len(raw)==20+58*count and first+count<=65536,'unknown item table')
        for i in range(count):
            a,b,kind,amount,modifier=struct.unpack_from('>II8xHhH',raw,20+58*i)
            key=0xd0000+first+i
            check(a==b==i and key not in catalog, 'invalid or duplicate USEI row')
            # Retain IDs for status / delayed / damaging items without
            # translating unverified effects into instant recovery.
            gain=max(0,amount) if modifier==0 else 0
            catalog[key]=(gain if kind==0 else 0,gain if kind==1 else 0)
    check(set(catalog)==set(range(0xd0000,0xd0040)), 'incomplete base and DLC USEI tables')
    drops=set()
    layouts=set()
    for pack in [data,*packs]:
        for path in sorted(pack.glob('stage/stage*_set*.dat')):
            check(path.name not in layouts,'duplicate SET')
            layouts.add(path.name)
            for name,body in placed(path):
                if name==b'attackBreakWall':
                    check(len(body) in (12,28,36),'unknown wall')
                    key=struct.unpack_from('>I',body,8)[0]
                    if key: drops.add(key)
                elif name==b'setItem':
                    check(body and len(body)%12==0,'invalid setItem')
                    drops.update(key for _,_,key in struct.iter_unpack('>III',body))
                elif name==b'treasureBox':
                    check(len(body)>=16 and len(body)%8==0,'invalid treasureBox')
                    drops.update(key for key,_ in struct.iter_unpack('>II',body[16:]))
    check(len(layouts)==22,'expected both difficulties for 11 chapters')
    for key in drops:
        check(0<key<0x80000000 and (key>>16!=13 or key in catalog),'invalid reward ID')
        catalog.setdefault(key,(0,0))
    print(f'layouts={len(layouts)} USEI=64 reward_IDs={len(drops)} catalog={len(catalog)}')
    return catalog

def export(data, out, dlc=None):
    if dlc is None: dlc = data.parents[2] / 'Android/data/net.dojutsu.harmony/files/user/0000000000000000/58410A7A/00000002'
    out.mkdir(mode=0o700,parents=True,exist_ok=True)
    catalog=provisions(data,dlc)
    f=data/'opd/enemy/troop'
    actor=Enemy(f/'p_troop.opd')
    check(len(actor.frames)==22 and not actor.sequences, 'incorrect troop atlas')
    blob=(f/'j_guru00.jnt2').read_bytes()
    check(struct.unpack_from('>hh',blob,34)==(0,-42),'bad guard pivot')
    life=enemies(data)['troop']
    check(0<life<100000, 'bad health')
    cpp=f'constexpr int health={life};\n'+rig(blob,len(actor.frames),guard=True)
    (out.parent/'guard.inc').write_text(cpp)
    write(out,'guard',{i:[(1,actor.render(i))] for i in range(len(actor.frames)) if actor.frames[i]})
    sprites=Prop(data/'gimmick/libra/p_hd_libra0.opd').actions()
    check(len(sprites)==11, 'unknown balance')
    write(out,'relics',sprites)
    (out.parent/'catalog.inc').write_text(''.join(f'{{0x{k:x},{h},{m}}},\n' for k,(h,m) in sorted(catalog.items())))

if __name__=='__main__':
    export(*map(Path,sys.argv[1:]))
