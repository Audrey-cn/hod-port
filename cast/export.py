"""Build the common actor clip set from loose OPD, CSR and COL resources."""
import struct
import sys
from pathlib import Path
from PIL import Image

HERE = Path(__file__).resolve().parent
sys.path.insert(0,str(HERE.parent/'actors'))
from export_actors import Actor,asset,check,combine,frames,label,mirror,section,sequences,write
from export_more import enemy_page,Enemy
from curves import Curves,track

ACTIONS = (0,1,5,8,9,10,19,20,30,114,116,118)
# Runtime action -> original OPD action. These ids belong to the animation
# catalog, not player ids / file positions in player_default.def.
PLAYERS = (
    ('', 'soma/p_soma.opd', (0,1,5,8,9,10,19,20,30,14,16,18)),
    ('', 'aru/P_ARU_00.OPD', (3,9,13,16,19,31,20,7,34,47,51,54)),
    ('', 'tpm/P_TPM.OPD', (0,1,5,8,9,10,12,14,20,34,36,38)),
    ('', 'syanoa/p_rplay.opd', (0,1,5,8,9,10,12,14,18,26,28,30)),
    ('', 'tpf/p_tpf.opd', (0,1,5,8,9,10,12,14,20,29,31,33)),
    ('', 'axe_pl/P_AXE_PL.OPD', (9,0,13,11,9,11,12,0,5,4,4,4)),
    ('Julius','julius/p_juli.opd', (0,1,5,8,9,10,12,20,26,14,16,18)),
    ('Yoko','yoko/p_yoko.opd', (0,1,5,8,9,10,12,26,28,14,16,18)),
    ('Richter','ric/P_0S_RIC.OPD', (0,2,47,4,6,9,50,7,40,10,11,12)),
    ('Maria','maria/P_2P_0.OPD', (0,1,5,8,9,10,12,14,20,29,30,31)),
    ('Simon','simon/p_simon.opd', (0,1,2,4,5,4,6,24,10,16,17,16)),
    ('Fuma','fuma/p_fuma.opd', (1,2,3,5,6,7,8,11,14,20,22,21)),
)

class Legacy(Actor):
    """Alucard and linked weapons use extra per-part marker words."""
    def __init__(self,path,alternate_col=None):
        data=path.read_bytes()
        check(data[:2]==b'\x03t' and struct.unpack_from('>I',data,32)[0]==len(data),'bad legacy OPD')
        self.col=asset(alternate_col or path.parent,label(section(data,0x2c),5),'col')
        pages=section(data,0x34)
        count,width=struct.unpack_from('>HB',pages)
        check(width==38 and len(pages)==16+count*width,'unsupported legacy pages')
        self.pages=[enemy_page(asset(path.parent,label(pages,16+i*width),'csr')) for i in range(count)]
        self.sequences=sequences(section(data,0x44))
        raw=bytearray(section(data,0x3c))
        n,h,b,t=struct.unpack_from('>HBBB',raw)
        check((h,b,t)==(45,8,22),'bad legacy part')
        pos=16
        self.extras={}
        for i in range(n):
            body,parts=struct.unpack_from('>HH',raw,pos+39)
            pos+=h+body*b
            for j in range(parts):
                v=struct.unpack_from('>HHH',raw,pos+16)
                if any(v):
                    self.extras[i,j]=v
                    raw[pos+16:pos+t]=bytes(6)
                pos+=t
        self.frames=frames(raw)
        check(all(k<len(self.frames) for seq in self.sequences for k,_ in seq),'bad legacy frame')

def source(data,dlc,idx):
    key,rel,_=PLAYERS[idx]
    root=dlc/('AddCharacter'+key)/'data' if key else data
    file=root/'opd/player'/rel
    return (Legacy if idx==1 else Enemy)(file)

def clip(actor,idx):
    steps=[]
    for k,d in actor.sequences[idx]:
        if not d: continue
        check(all(p[2]<len(actor.pages) for p in actor.frames[k]),'OPD references invalid page')
        sprite=actor.render(k) if actor.frames[k] else (0,0,Image.new('RGBA',(1,1)))
        steps.append((d,sprite))
    check(bool(steps),'missing animation')
    return steps

# Only three attack stances are mapped here. Do not assume actor OPD and
# weapon OPD keys have matching boundaries, even where total lengths match.
def layer(body, effect, compose=combine):
    def valid(seq):
        for d,sprite in seq:
            check(type(d) is int and d>=0,'bad duration')
            if d:
                yield d,sprite
    main,fx=valid(body),valid(effect)
    current=next(main,None)
    check(current is not None,'empty base clip')
    remaining=next(fx,None)
    out=[]
    while current or remaining:
        if current: base=current[1]
        t=min(s[0] for s in (current,remaining) if s)
        out.append((t,compose([base,remaining[1]]) if remaining else base))
        if current:
            current=(current[0]-t,base) if current[0]>t else next(main,None)
        if remaining:
            remaining=(remaining[0]-t,remaining[1]) if remaining[0]>t else next(fx,None)
    return out

# Filename, three timelines, vertical anchor in actor space. These
# attachment choices represent the default body clips only.
MAIN_WEAPON={
    1:('ar/P_ARSW00.OPD',(0,1,3),(-25,-25,-25)),
    2:('wp/p_wp75.opd',(0,0,0),(0,16,0)),
    3:('wp/p_rap0b.opd',(0,0,0),(0,16,0)),
    4:('wp/p_wp79.opd',(0,0,0),(0,16,0)),
    6:('wp/p_wpa9.opd',(0,1,2),(0,0,0)),
    8:('wp/p_wp74.opd',(0,0,0),(0,16,0)),
    9:('wp/p_wpa5.opd',(0,0,0),(-30,-12,-30)),
    10:('wp/p_wpaa.opd',(0,1,0),(0,0,0)),
    11:('wp/p_wpad.opd',(0,2,1),(0,0,0)),
}

def translated(sequence,xoff,yoff):
    return [(d,(x+xoff,y+yoff,img)) for d,(x,y,img) in sequence]

def bind(data,dlc,idx,curves=None):
    actor=source(data,dlc,idx)
    key,_,ids=PLAYERS[idx]
    check(len(ids)==len(ACTIONS),'action set')
    result={}
    for aid,k in zip(ACTIONS,ids):
        check(0<=k<len(actor.sequences),'bad binding')
        if isinstance(actor,Legacy):
            check(not set(j for j,_ in actor.extras).intersection(j for j,d in actor.sequences[k] if d),
                  'unhandled extended body part')
        steps=clip(actor,k)
        if idx==5:steps=[(d,mirror(s)) for d,s in steps]
        result[aid]=steps
    # Anchor all actions to the original idle sole, regardless of pose.
    sole={1:25,5:25,8:24,9:22}.get(idx,0)
    for d,(x,y,img) in result[0]:
        check(y+img.getbbox()[3]==sole,'idle pivot drift')
    result={k:translated(v,0,-sole) for k,v in result.items()}
    if idx in MAIN_WEAPON:
        file,clips,offsets=MAIN_WEAPON[idx]
        root=dlc/('AddCharacter'+key)/'data' if idx in (10,11) else data
        path=root/'opd/weapon'/file
        if idx==1:
            weapon=Legacy(path)
            check(all(a==0 and b in range(184,216) and c in (0,1) for a,b,c in weapon.extras.values()),'unknown sword layer marker')
        elif idx==11:
            weapon=Legacy(path,root/'opd/player/fuma')
            check(not weapon.extras,'unexpected weapon marker')
        else:
            weapon=Enemy(path)
        for aid,k,dy in zip(ACTIONS[-3:],clips,offsets):
            steps=translated(clip(weapon,k),0,dy)
            if idx==9:steps=translated(steps,20,0)
            result[aid]=layer(result[aid],steps)
            if curves:
                contacts=track(path,weapon.sequences[k],(20 if idx==9 else 0,dy),False,False)
                curves.add(sum(dt for dt,_ in result[aid]),contacts)
    elif curves:
        root=dlc/('AddCharacter'+key)/'data' if key else data
        path=root/'opd/player'/PLAYERS[idx][1]
        for aid,k in zip(ACTIONS[-3:],ids[-3:]):
            contacts=track(path,actor.sequences[k],(0,-sole),idx==5,True)
            curves.add(sum(dt for dt,_ in result[aid]),contacts)
    return result

def portraits(data,out,dlc=None):
    sys.path.insert(0,str(HERE.parent/'hud'))
    from export_hud import surface
    from PIL import ImageDraw
    indices=(0,1,2,5,6,None,3,7,4,8,9,10)
    atlas=Image.new('RGBA',(576,432))
    originals=[]
    for idx in range(len(PLAYERS) if dlc else 6):
        key=PLAYERS[idx][0]
        root=dlc/('AddCharacter'+key)/'data' if key else data
        face=indices[idx]
        if face is None:
            # The bonus axe armour has no g_face. Use its own helmet and
            # the original 90-pixel portrait aperture, keeping hard pixels.
            _,_,sprite=bind(data,dlc,idx)[0][0][1]
            head=sprite.crop(sprite.getbbox())
            check(head.width>=26 and head.height>=22,'axe helmet missing')
            head=head.crop((4,0,26,22)).resize((90,90),Image.Resampling.NEAREST)
            aperture=Image.new('L',(90,90))
            ImageDraw.Draw(aperture).ellipse((0,0,89,89),fill=255)
            tile=Image.new('RGBA',(144,144))
            tile.paste(head,(27,41),aperture)
        else:
            tile=surface(root/'menu'/('g_face%02d.dds'%face),(144,144),'ARGB')
        check(tile.getchannel('A').getbbox() and tile.tobytes() not in originals,
              'blank or duplicate portrait')
        originals.append(tile.tobytes())
        atlas.paste(tile,(144*(idx%4),144*(idx//4)))
    dest=out/'portraits.png'
    atlas.save(dest)
    with Image.open(dest) as saved:
        check(saved.size==atlas.size and saved.mode=='RGBA','portrait dimensions')
        for idx,pixels in enumerate(originals):
            x,y=144*(idx%4),144*(idx//4)
            check(saved.crop((x,y,x+144,y+144)).tobytes()==pixels,'portrait mismatch')
    print('portraits',len(originals),'verified')

def export(data,out,dlc=None):
    from check_atlas import verify_atlas
    out.mkdir(parents=True,exist_ok=True)
    curves=Curves()
    for idx in range(1,len(PLAYERS) if dlc else 6):
        actions=bind(data,dlc,idx,curves)
        name='cast'+str(idx)
        write(out,name,actions)
        verify_atlas(out,name,actions)
    curves.write(out.parent/"blades.inc")
    portraits(data,out,dlc)

if __name__=='__main__':
    if len(sys.argv) not in (3,4):
        raise SystemExit('usage: cast/export.py data assets [DLC]')
    export(*map(Path,sys.argv[1:]))
