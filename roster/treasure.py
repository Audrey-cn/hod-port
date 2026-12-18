"""Offline extraction of the seven chest source lists and role predicates."""
from pathlib import Path
import os
import struct
import sys
from export import HERE, merge, require, i16, u16, rows
from names import groups

# Base title 0x821d4418. The TU2 generated lookup uses 0x821d4878.
BASE = (0,1,41,51,551,1551,1651,1851,1861,2061,2161,2211,2221,2321,7321,8321,8331)
# Archive tag, offset of the eligibility u32, offset of the external-list
# pair (i16 group, i16 enabled). None means that the field is never read.
KINDS = {
    3:(b'WEPN',52,0), 4:(b'GURD',16,8), 5:(b'SWPN',30,60),
    6:(b'SOUL',8,54), 7:(b'DKMG',42,52), 8:(b'LERN',42,None),
    9:(b'GLYP',42,None), 10:(b'SPRT',42,None), 11:(b'BST4',42,None),
    12:(b'MART',40,50), 13:(b'USEI',None,8)
}

def extract(data,dlc):
    files=[*sorted((data/'player').glob('*set.dat')),*sorted(dlc.glob('*/data/item/*.dat'))]
    tables=merge(f.read_bytes() for f in files)
    bank=groups((data/'text/textres_en.txrc').read_bytes())[13]
    # Only retain the universal item types actually seen in the supplied SET
    # and the explicit fallback. Avoid fabricating type 1 and 2 item metadata.
    ids={0x10003,0x10004,0x10005,0x10006,0x20001}
    kinds=[(0,0,base) for base in BASE[:3]]
    masks=[]
    pool=[]
    extra=[]
    for category,(tag,role,pos) in KINDS.items():
        table=tables[tag]
        require(set(table)==set(range(len(table))),'noncontiguous '+tag.decode())
        require(len(table)<=BASE[category+1]-BASE[category],'ID overflow')
        kinds.append((len(masks),len(table),BASE[category]))
        for i,record in sorted(table.items()):
            key=category<<16|i
            ids.add(key)
            if role is not None:
                mask=struct.unpack_from('>I',record,role)[0]
            else:
                # Only Yoko and Maria pass the USEI index 62 exception.
                mask=0x180 if i==62 else 0xffff
            require(0<mask<=0xffff,'role mask exceeds known roster')
            masks.append(mask)
            if pos is not None and i16(record,pos+2)!=0:
                group=i16(record,pos)
                if group>=0: pool.append((group,mask,key))
            if tag==b'MART':
                token=struct.unpack_from('>I',record,0)[0]
                require(token<len(bank) and bank[token].isprintable(),'unreadable martial art')
                extra.append((BASE[category]+i,bank[token]))
    # Python's stable sort preserves sub_823A9CD0's category / item sequence.
    pool.sort(key=lambda entry:entry[0])
    require(len(masks)==627 and len(extra)==11,'unexpected table version')
    attrs=[(u16(record,14),i16(record,54)) for _,record in sorted(tables[b'GURD'].items())]
    require(all(i16(record,22)==0 for record in tables[b'WEPN'].values()),'new weapon stat modifier')
    return ids,kinds,masks,pool,extra,attrs

def build(data,dlc):
    ids,kinds,masks,pool,extra,attrs=extract(data,dlc)
    out=HERE/'private'
    out.mkdir(mode=0o700,exist_ok=True)
    cpp=rows('categories','Category',kinds)
    cpp+='inline constexpr std::uint16_t masks[]={\n'
    cpp+=''.join(','.join(map(str,masks[i:i+16]))+',\n' for i in range(0,len(masks),16))+'};\n'
    cpp+=rows('pool','Extra',pool)
    cpp+=rows('attributes','ArmorMod',attrs)
    (out/'treasure.inc').write_text(cpp,encoding='ascii')
    (out/'extra.inc').write_text(''.join(f'{{0x{key:x},0,0}},\n' for key in sorted(ids)),encoding='ascii')
    (out/'extra.tsv').write_text(''.join(f'{key}\t{name}\n' for key,name in extra),encoding='utf-8')
    print('treasure:',len(ids),'IDs,',len(pool),'enabled rows,',len({x[0] for x in pool}),'groups,',len(extra),'martial names')

if __name__=='__main__':
    os.umask(0o077)
    build(*map(Path,sys.argv[1:]))
