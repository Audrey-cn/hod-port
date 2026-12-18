"""Build read-only tables from the supplied original and add-on packages."""
import hashlib
import os
import struct
import sys
from pathlib import Path
from heroes import parse_heroes
from programs import PROGRAMS

HERE = Path(__file__).resolve().parent
LAYOUT = {
    b'WEPN': (3,150), b'GURD': (1,78), b'USEI': (1,58),
    b'SWPN': (3,70), b'SOUL': (1,60), b'GLYP': (1,62),
    b'SPRT': (1,62), b'BST4': (1,62), b'DKMG': (1,62),
    b'LERN': (1,58), b'MART': (1,60), b'PSKL': (1,12),
    b'SPCL': (1,54), b'UNON': (1,36), b'WSKL': (1,54)
}
# In-game numeric character IDs, independent of order on disk or in the picker.
ORDER = (1,2,3,6,7,16,4,8,5,9,10,11)
FAMILIES = {b'SOUL': (0,1651), b'DKMG': (1,1851), b'SWPN': (2,1551),
            b'GLYP': (3,2061), b'LERN': (4,1861), b'SPRT': (5,2161), b'BST4': (6,2211)}

def require(test, msg):
    if not test:
        raise ValueError(msg)

def parse_table(data):
    require(len(data)>=20, 'truncated item table')
    tag,version,count,first=struct.unpack_from('>4s3I',data)
    require(tag in LAYOUT, 'unknown item table')
    expected,size=LAYOUT[tag]
    require(version==expected and 0<count<=4096 and first+count<=4096,'bad item header')
    require(len(data)==20+size*count, 'item stride or trailer changed')
    return tag,first,[data[20+i*size:20+(i+1)*size] for i in range(count)]

def merge(files):
    tables={tag:{} for tag in LAYOUT}
    for data in files:
        tag,first,rows=parse_table(data)
        table=tables[tag]
        require(not table.keys() & set(range(first,first+len(rows))), 'overlapping add-on item ranges')
        table.update(enumerate(rows,first))
    for tag,table in tables.items():
        require(table,'missing table '+tag.decode())
    return tables

def u16(data, offset):
    return struct.unpack_from('>H',data,offset)[0]

def i16(data, offset):
    return struct.unpack_from('>h',data,offset)[0]

def init(values):
    return '{'+','.join(map(str,values))+'}'

def rows(name,kind,values):
    return 'inline constexpr '+kind+' '+name+'[]={\n'+',\n'.join(map(init,values))+'\n};\n'

def skill_rows(tables):
    skills=[]
    for tag,(family,base) in FAMILIES.items():
        for i,b in sorted(tables[tag].items()):
            effect=-1
            if tag==b'SWPN':
                power,cost,delay,mask=[u16(b,n) for n in (10,16,20,32)]
                if b[46:48]==b'UY' and b[48:50].isdigit():
                    effect=int(b[48:50])
            elif tag==b'SOUL':
                power,cost,delay=[u16(b,n) for n in (34,42,46)]
                mask=1 if u16(b,48) in (21,23) else 0
            else:
                power,cost,delay,mask=[i16(b,n) for n in (28,36,40,44)]
            sid=base+i
            # Retain raw type/element/instance limits separately from family.
            # SWPN packs its count in byte 18, and its action key at +22.
            if tag==b'SWPN':
                elem,kind,count,selector=u16(b,6),u16(b,22),b[18],u16(b,22)
            elif tag==b'SOUL':
                elem,kind,count,selector=[u16(b,n) for n in (18,48,44,14)]
            else:
                elem,kind,count,selector=[u16(b,n) for n in (12,10,38,46)]
            code=PROGRAMS.get(sid,'Unbound')
            require(not (power>0 and mask and cost>0) or sid in PROGRAMS,'missing offensive action '+str(sid))
            require(code=='Unbound' or (mask and 0<=cost<=100 and (cost or sid==2214)),'unexpected active data')
            # sub_8246EA48 reads SOUL+12. Only subtypes 5, 9 and 14
            # enter the continuous drain handler in sub_824501D0.
            mode=u16(b,12) if tag==b'SOUL' else 0
            if mode in (5,9,14):
                require(kind==23 and 0<cost<=60,'unexpected channel rate')
            skills.append([sid,family,mask,power,cost,delay,effect,elem,kind,count,selector,'Pattern::'+code,mode])
    return skills

def generate(data,dlc=None):
    paths=[data/'player/player_default.def']
    packages=sorted((data/'player').glob('*set.dat'))
    if dlc is not None:
        require(dlc.is_dir(),'add-on folder missing')
        paths.extend(sorted(dlc.glob('AddCharacter*/data/player/*.def')))
        packages.extend(sorted(dlc.glob('*/data/item/*.dat')))
    defs=[p.read_bytes() for p in paths]
    blocks=[p.read_bytes() for p in packages]
    tables=merge(blocks)
    roster={}
    for raw in defs:
        for h in parse_heroes(raw):
            require(h['id'] in ORDER and h['id'] not in roster,'unexpected or duplicate hero')
            # A source selector is never derived from transient UI row order.
            roster[h['id']]=h
    ordered=ORDER if dlc is not None else ORDER[:6]
    require(set(roster)==set(ordered),'incomplete character set')
    heroes=[];weapons=[];guards=[]
    for rid in ordered:
        h=roster[rid]
        slots=h['slots']
        heroes.append([rid,'"'+h['name']+'"','"'+h['asset']+'"',h['hp'],h['mp'],
                       init(h['stats']),init(slots),len(h['skills']),init(h['skills'])])
    for i,b in sorted(tables[b'WEPN'].items()):
        sprites=[b[83+4*n] for n in range(11)]
        weapons.append([51+i,u16(b,54),u16(b,6),u16(b,28),u16(b,30),init(sprites)])
    for i,b in sorted(tables[b'GURD'].items()):
        # sub_8245E2B0 adds five signed values to +28..+44. The next
        # field (+56) instead contributes to the separate +8 total.
        guards.append([551+i,u16(b,18),u16(b,12),i16(b,60),init(i16(b,k) for k in range(46,56,2))])
    skills=skill_rows(tables)
    # Only confirm primary equipment and active offensive slots, do not
    # manufacture meanings for growth flags, alternate slots or passive rows.
    for rid,h in roster.items():
        w,_,_,a,*_=h['slots']
        sid=h['slots'][8]
        if rid==16:
            require(not any(h['slots']),'new special-role schema')
            continue
        bit=1<<(rid-1)
        require(any(row[0]==w and row[1]&bit for row in weapons),'weapon binding '+h['name'])
        require(any(row[0]==a and row[1]&bit and row[2]==2 for row in guards),'armor binding '+h['name'])
        require(any(row[0]==sid and row[2]&bit and row[3]>0 and row[4]>0 for row in skills),
                'skill binding '+h['name'])
        for sid in h['skills']:
            require(any(row[0]==sid for row in skills),'unmapped skill list '+h['name'])
    # Include opaque source bytes in a local sidecar and in content identity.
    # Original credentials, filenames and absolute paths never enter the pack.
    archive=b''.join(struct.pack('>I',len(b))+b for b in defs+blocks)
    ident=hashlib.sha256(archive).hexdigest()
    cpp='inline constexpr std::uint64_t contentHash=0x'+ident[:16]+'ULL;\n'
    cpp+=rows('heroes','Hero',heroes)+rows('weapons','Weapon',weapons)
    cpp+=rows('guards','Guard',guards)+rows('skills','Skill',sorted(skills))
    cpp+=rows('sources','Source',[(f'"{tag.decode()}"',len(table),LAYOUT[tag][1]) for tag,table in tables.items()])
    print('roster:',len(heroes),'heroes,',len(packages),'tables,',sum(map(len,tables.values())),'records,',
          len(weapons),'weapons,',len(guards),'armor/accessories,',len(skills),'family entries')
    for tag,table in tables.items():
        print(tag.decode(),len(table))
    return cpp,archive

def dual(data,dst):
    from names import groups
    tag,first,records=parse_table((data/'player/unionset.dat').read_bytes())
    require((tag,first,len(records))==(b'UNON',0,9),'unsupported union table')
    bank=groups((data/'text/textres_en.txrc').read_bytes())[13]
    labels=[];moves=[]
    for record in records:
        title=struct.unpack_from('>I',record)[0]
        require(title<len(bank) and bank[title] and bank[title].isprintable(),'bad union title')
        labels.append(bank[title])
        move=[u16(record,k) for k in (14,20,22,24,26)]
        require(all(move) and move[1]<=100,'invalid union parameters')
        moves.append(move)
    (dst/'dual.inc').write_text(rows('programs','Program',moves),encoding='ascii')
    assets=HERE.parent/'private/assets'
    assets.mkdir(mode=0o700,parents=True,exist_ok=True)
    (assets/'dual.txt').write_text(''.join(name+'\n' for name in labels),encoding='utf8')

def main():
    os.umask(0o077)
    dst=HERE/'private'
    dst.mkdir(exist_ok=True,mode=0o700)
    text,archive=generate(*map(Path,sys.argv[1:]))
    (dst/'tables.inc').write_text(text,encoding='ascii')
    (dst/'source.pack').write_bytes(archive)
    dual(Path(sys.argv[1]),dst)
if __name__=='__main__':
    main()
