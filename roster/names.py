"""Import display names by source record and owning package, never row order."""
from pathlib import Path
import os,struct,sys
from functools import lru_cache
from export import FAMILIES,parse_table,require

# Runtime base ID, TXRC category, record byte offset of the name index.
LOOKUP={b'WEPN':(51,0,56), b'GURD':(551,2,0), b'USEI':(0xd0000,4,0)}
LOOKUP.update({tag:(base,13,34 if tag==b'SWPN' else 0)
               for tag,(_,base) in FAMILIES.items()})

def groups(b):
    # The original text accessor in the supplied generated code uses the
    # upper ten bits for byte length and the low 22 for the pool offset.
    require(len(b)>=128 and b[:4]==b'TXRC','invalid TXRC')
    version,root,group,index,pool=struct.unpack_from('>5I',b,8)
    require((version,root,group,index)==(1,32,48,128) and index<=pool<=len(b)
            and struct.unpack_from('>HH',b,root)==(17,0),'unsupported TXRC directory')
    result={}
    for g in (0,2,4,13):
        count,first=struct.unpack_from('>HH',b,group+4*g)
        require(index+4*(first+count)<=pool,'TXRC directory overflow')
        texts=[]
        for j in range(first,first+count):
            value=struct.unpack_from('>I',b,index+4*j)[0]
            start=pool+(value&0x3fffff)
            end=start+(value>>22)
            require(end<=len(b),'TXRC string overflow')
            token=bytes(b[p]^((b[4+p%3]+(p//3)*b[7])&255) for p in range(start,end))
            texts.append(token.decode('utf8'))
        result[g]=texts
    return result

def collect(data,dlc):
    @lru_cache(None)
    def text(folder):
        paths=list((folder/'text').glob('textres*_en.txrc'))
        require(len(paths)==1,'expected one local language bank')
        return groups(paths[0].read_bytes())
    names={}
    for f in [*sorted((data/'player').glob('*set.dat')),*sorted(dlc.glob('*/data/item/*.dat'))]:
        tag,first,rows=parse_table(f.read_bytes())
        if tag not in LOOKUP:continue
        base,g,offset=LOOKUP[tag]
        bank=text(f.parent.parent)[g]
        for i,row in enumerate(rows,first):
            pos=struct.unpack_from('>I',row,offset)[0]
            require(pos<len(bank),'unresolved name index')
            label=bank[pos]
            require(label and all(ch.isprintable() or ch=='\u3000' for ch in label),
                    'control character in item title '+str(i+base))
            require(i+base not in names,'duplicate runtime key')
            names[i+base]=label
    require(len(names)==145+250+157+64,'incomplete name table')
    return names

def build(data,out,dlc):
    names=collect(data,dlc)
    out.mkdir(mode=0o700,parents=True,exist_ok=True)
    (out/'names.tsv').write_text(''.join(f'{key}\t{label}\n' for key,label in sorted(names.items())),encoding='utf8')
    print('localized',len(names),'equipment, skill and consumable names')
if __name__=='__main__':
    os.umask(0o077)
    build(*map(Path,sys.argv[1:]))
