"""Local import of first-chapter OPD actors, using the same eight-column API."""
from pathlib import Path
import os,struct,sys
from export_actors import Actor, asset, check, frames, label, mirror, section, sequences, texture, write

# Keys match the actual stage names, even when the original directory differs.
SOURCES={
    'armc02':'enemy/armc02/p_armc02.opd',
    'axe_am':'enemy/axe_am/P_AXE_AM.OPD',
    'ya_skl':'enemy/ya_skl/p_ya_skl.opd',
    'amala':'enemy/amala/p_amala.opd',
    'sf_bor':'enemy/sf_bor/p_sf_bor.opd',
    'nirus':'enemy/nirus/p_nirus.opd',
    'eye':'enemy/eye/p_eye.opd',
    'honeb':'enemy/honeb/p_honeb.opd',
    'fm68':'enemy/fm68/p_fm68.opd',
    'boosk':'enemy/boosk/p_boosk.opd',
    'minoHD':'enemy/mino_HD/p_mino_HD.opd',
    'fafni':'boss/fafni/p_fafni_00.opd',
}

# Each grounded body's original origin is offset from the common foot line.
# Keep a stable offset across poses (including kicks and raised legs).
# Detached projectiles and airborne actors keep their own OPD origin.
FOOT={
    'axe_am':(25,(6,7)),
    'ya_skl':(20,(6,)),
    'fm68':(27,(4,5,6)),
    'boosk':(24,(5,6,7)),
    'minoHD':(40,(6,)),
    'fafni':(1,(1,)),
}

# These two projectiles have their own OPD frame and rectangle but no
# timeline. Append a one-frame loop without changing any existing action IDs.
DETACHED={'ya_skl':(6,20), 'amala':(7,16)}
def with_detached(key,seqs):
    if key not in DETACHED:return seqs
    action,frame=DETACHED[key]
    check(len(seqs)==action,'unexpected number of actions for '+key)
    return [*seqs,[(frame,1)]]

def enemy_page(blob):
    # CSR 0x388/396 have different editor headers but the identical pixel layout.
    if blob[:2] in (b'\x03\x88',b'\x03\x96',b'\x03\x92'):
        check(len(blob)==8752 and blob[2:8]==b'900822' and blob[32:36]==b'\0\x80\0\x80'
              and blob[38:40]==b'\x08\x08','unknown CSR version')
        blob=b'\x03t'+blob[2:]
    return texture(blob)

class Enemy(Actor):
    def __init__(self,source):
        blob=source.read_bytes()
        check(blob[:2]==b'\x03t' and struct.unpack_from('>I',blob,32)[0]==len(blob),'invalid OPD')
        self.col=asset(source.parent,label(section(blob,0x2c),5),'col')
        table=section(blob,0x34)
        count,stride=struct.unpack_from('>HB',table)
        check(stride==38 and len(table)==16+count*stride,'invalid OPD page table')
        self.pages=[enemy_page(asset(source.parent,label(table,16+i*stride),'csr')) for i in range(count)]
        self.frames=frames(section(blob,0x3c))
        self.sequences=sequences(section(blob,0x44))
        check(all(k<len(self.frames) for seq in self.sequences for k,t in seq),'invalid frame reference')

    def right_facing(self,key):
        offset,detached=FOOT.get(key,(0,()))
        result={}
        for action,steps in enumerate(with_detached(key,self.sequences)):
            dy=0 if action in detached else offset
            result[action]=[]
            for frame,n in steps:
                if not n:continue
                x,y,im=mirror(self.render(frame))
                result[action].append((n,(x,y-dy,im)))
        return result

def export(data,out):
    os.umask(0o077)
    out.mkdir(mode=0o700,parents=True,exist_ok=True)
    for key,source in SOURCES.items():
        actor=Enemy(data/'opd'/source)
        write(out,key,actor.right_facing(key))

if __name__=='__main__':
    if len(sys.argv)!=3:
        raise SystemExit('usage: export_more.py GAME_DATA/data PRIVATE_OUTPUT')
    export(Path(sys.argv[1]),Path(sys.argv[2]))
