"""Independent bounds and import determinism checks; no device or network."""
from pathlib import Path
import sys,struct
from export import generate,parse_table,merge,parse_heroes

def reject(fn,raw):
    try:
        fn(raw)
    except ValueError:
        return
    raise AssertionError('invalid input accepted')

root=Path(sys.argv[1])
data=(root/'player/player_default.def').read_bytes()
for cut in range(len(data)):
    reject(parse_heroes,data[:cut])
reject(parse_heroes,data+b'\0')
for index,value in [(3,0),(7,0),(108,ord('/')),(124,ord('.')),(142,9)]:
    bad=bytearray(data);bad[index]=value
    reject(parse_heroes,bad)
heroes=parse_heroes(data)
assert struct.pack('>I',len(heroes))+b''.join(hero['raw'] for hero in heroes)==data
for f in (root/'player').glob('*set.dat'):
    blob=f.read_bytes()
    tag,first,rows=parse_table(blob)
    assert first==0 and b''.join(rows)==blob[20:]
    for broken in (blob[:-1],blob+b'\0',blob[:4]+b'\0'*4+blob[8:],blob[:12]+b'\xff'*4+blob[16:]):
        reject(parse_table,broken)
    reject(merge,[blob,blob])
source,archive=generate(*map(Path,sys.argv[1:]))
private=Path(__file__).resolve().parent/'private'
assert (private/'tables.inc').read_text()==source
assert (private/'source.pack').read_bytes()==archive
print('deterministic source, exact opaque data, header bounds and duplicate rejection OK')
