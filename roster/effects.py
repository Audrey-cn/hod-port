"""Import OPD clips at original resolution, preserving native sequence timings.

This is a visual binding. Source routines that launch, accelerate, branch and
expire projectiles do not live in the sprite files. Never derive those timers
from the duration or the number of frames.
"""
import os
import sys
from pathlib import Path
from collections import Counter
from functools import lru_cache

HERE=Path(__file__).resolve().parent
sys.path[:0]=[str(HERE),str(HERE.parent),str(HERE.parent/'actors')]
from export import FAMILIES, merge, skill_rows, u16, require
from export_more import Enemy, write, mirror
from programs import PROGRAMS
from combat import Common

class Sheet(Enemy):
    def page(self,i,bank):
        if self.col[8]==6:
            return Common.page(self,i,bank)
        return super().page(i,bank)

# A positive or zero selector denotes a timeline. Negative index -1-n
# denotes the nth detached, static sprite with no timeline in this OPD.
def frame(i):
    return -1-i

# UY sheet strings are embedded in the original item rows. The specific
# detached frames were identified visually and are not XEX trace results.
SUB={
    1551:('uy00',frame(15)),1552:('uy00',frame(4)),1553:('uy01',frame(0)),
    1554:('uy00',frame(0)),1555:('uy00',frame(16)),1556:('uy00',frame(13)),
    1557:('uy02',frame(0)),1558:('uy02',0),1559:('uy04',frame(1)),
    1560:('uy04',frame(0)),1561:('uy02',frame(5)),1562:('uy02',frame(14)),
}
# Original sprites with a fitted association to the projectile family.
FIT={
    1563:('ub00',frame(0)),1564:('uy0a',0),1565:('uy0a',1),1566:('uy0a',2),
    1567:('uy0a',3),1568:('uy02',1),1569:('ram06',1),1570:('uy04',frame(8)),
    1651:('ram04',0),1652:('ram0b',frame(1)),1653:('ub02',frame(1)),
    1655:('ub03',0),1656:('es06',frame(4)),1657:('ram0b',frame(1)),
    1658:('ram03',0),1659:('ub01',frame(8)),1660:('ub00',frame(0)),
    1664:('ub05',1),1666:('es05',1),1667:('mg0e',0),1669:('gs08',0),
    1671:('ub01',frame(12)),1672:('ram04',0),1673:('es00',0),1674:('ya_skl',frame(20)),
    1675:('ub01',frame(0)),1676:('ram0b',frame(1)),1677:('es01',frame(0)),
    1680:('ub02',frame(1)),1684:('gs16',2),1685:('mg06',frame(7)),
    1687:('es00',frame(1)),1688:('ub09',1),1692:('gs08',0),1694:('es02',1),
    1698:('ub12',0),1700:('ram04',0),1704:('ub08',0),1705:('ub18',0),
    1707:('ub00',frame(0)),1708:('gs14',0),1712:('uy0a',2),
    1713:('gs16',2),1715:('ub0f',0),1717:('gs08',0),1718:('ub12',0),
    1722:('ya_skl',frame(20)),1723:('es02',1),1729:('ub02',frame(1)),
    1852:('es05',1),1853:('ram00',0),1854:('gs16',2),1855:('es05',0),
    1862:('ub01',frame(0)),1863:('es00',2),1864:('ya_skl',frame(20)),
    1865:('ub11',1),1866:('mg0e',0),1867:('ram0b',frame(1)),1869:('ram00',0),1870:('mg06',frame(7)),1875:('mg0e',0),
    1873:('ram03',0),1874:('ram04',0),1877:('ub02',frame(1)),
    1878:('ram04',0),1879:('ram00',0),1881:('mg13',1),1882:('es05',1),1884:('ram12',0),1885:('ya_skl',frame(20)),1886:('ub02',frame(1)),
    2061:('ram00',0),2062:('ram02',frame(0)),2063:('ram04',0),2064:('ram0b',frame(1)),
    2066:('ram12',2),2067:('ram13',0),2068:('ram06',1),
    2161:('sp07',2),2162:('ram03',frame(0)),2163:('ram05',1),
    2211:('mws00',0),2212:('mws00',3),2213:('mws00',1),2214:('mws00',2),2215:('es00',frame(9)),
}
# The corresponding source enemies have named OPD timelines for their attacks
# and the summoned forms. These choices remain visual fits without a trace.
FIT.update({
    1706:('ukback',3),1710:('bel',2),1713:('fcbat',1),1715:('fccrow',1),
    1716:('fcfishman',2),1717:('fcghost',0),1718:('fcmeduhead',0),
    1719:('fcnomi',2),1720:('fcnomi',3),1721:('fcpanther',2),
    1722:('fcskl',7),1723:('fcwhitedra',1),1724:('fczombi',0),
    1725:('fcbigbat',1),1726:('fcmedusa',0),1727:('fcmummy',1),
    1729:('fcdeath',1),1730:('fccommon',4),1731:('fumacom',0),
    1732:('sklsimon',0),1733:('hisyouka',0),1734:('hannya',1),
    1735:('ketsugan',0),1736:('higuru',0),1737:('dokugan',0),
    1738:('ryukotsu',11),1739:('kyokotsu',1),1740:('ryukibi',0),
    1884:('fccommon',1),1885:('fcskl',7),1886:('fcdeath',1),
})
# Inferred element groups, never treated as verified script dispatch.
ELEMENT={
    0:((128,'es05',1),(8,'ub11',1),(16,'ram02',frame(0)),(32,'ram04',0),
       (64,'ub12',0),(1,'ub01',frame(8)),(4,'ub00',frame(0)),(2,'ub01',frame(11))),
    4:((128,'es05',1),(8,'gs0f',0),(16,'mg06',frame(7)),(32,'ram04',0),
       (64,'mg13',1),(1,'mg06',frame(0)),(4,'ub00',frame(0)),(2,'mg06',frame(3))),
}
def choose(sid,family,flags,effect):
    if sid in SUB:
        src,index=SUB[sid]
        require(src=='uy%02x'%effect,'subweapon source changed')
        return src,index,'tag'
    if sid in FIT:
        return (*FIT[sid],'fit')
    require(family in ELEMENT,'unbound family for skill '+str(sid))
    for bit,src,index in ELEMENT[family]:
        if flags&bit:
            return src,index,'element'
    return ('ub12' if family==0 else 'mg0e'),0,'family'

def centered(a,index):
    seq=a.sequences[index] if index>=0 else [(-1-index,1)]
    poses=[]
    for k,d in seq:
        if not d or not a.frames[k]:continue
        x,y,im=a.render(k)
        # The source engine alternates flat subtractive/flash masks with a
        # color key. Alpha-over cannot reproduce that blend. Keep the prior
        # color pose during that interval rather than drawing opaque disks.
        if poses and len(im.getcolors(256) or ())==2:
            n,px,py,previous=poses[-1]
            poses[-1]=(n+d,px,py,previous)
            continue
        b=im.getbbox()
        if b:poses.append((d,x+b[0],y+b[1],im.crop(b)))
    require(poses,'no visible frame')
    # Subtract one stable pivot per clip to preserve internal pose motion.
    cx=(min(x for d,x,y,im in poses)+max(x+im.width for d,x,y,im in poses))//2
    cy=(min(y for d,x,y,im in poses)+max(y+im.height for d,x,y,im in poses))//2
    return [(d,(x-cx,y-cy,im)) for d,x,y,im in poses]

def export(data,out,dlc):
    out.mkdir(mode=0o700,parents=True,exist_ok=True)
    tables=merge([p.read_bytes() for p in [*sorted((data/'player').glob('*set.dat')),
                                        *sorted(dlc.glob('*/data/item/*.dat'))]])
    tags={n:(tag,base) for tag,(n,base) in FAMILIES.items()}
    paths={}
    for p in [*sorted((data/'opd/skill').rglob('*.opd')),
              *sorted(dlc.glob('*/data/skill/*/*.opd')),*sorted(dlc.glob('*/data/shot/*/*.opd'))]:
        paths.setdefault(p.stem.lower()[2:],p)
    paths['ya_skl']=data/'opd/enemy/ya_skl/p_ya_skl.opd'
    for source in sorted(dlc.glob('*stagepack*/data/enemy/*/*.*')):
        if source.suffix.lower()=='.opd':
            paths.setdefault(source.stem.lower()[2:],source)
    @lru_cache(None)
    def read(key):
        return Sheet(paths[key])
    @lru_cache(None)
    def clip(key,index):
        poses=centered(read(key),index)
        if key in {'fcfishman','fcnomi','fcpanther','fcwhitedra','fczombi','fcmummy',
                   'sklsimon','hisyouka','ryukibi','bel','fccrow','fcbat'}:
            return [(d,mirror(sprite)) for d,sprite in poses]
        return poses
    actions={}
    report=[]
    for sid,family,mask,power,cost,delay,effect,*extra in sorted(skill_rows(tables)):
        if sid not in PROGRAMS:continue
        tag,base=tags[family]
        flags=u16(tables[tag][sid-base],18 if family==0 else 6 if family==2 else 12)
        key,index,basis=choose(sid,family,flags,effect)
        actions[sid]=clip(key,index)
        selector='clip_'+str(index) if index>=0 else 'frame_'+str(-1-index)
        report.append((sid,tag.decode(),key,selector,basis))
    require(len(actions)==len(report),'overlapping skill id')
    # Effects for transitions from bottle -> holy flame or fuse -> blast.
    for key,src,which in ((3001,'uy01',0),(3002,'es05',2),(3003,'fccommon',5),(3004,'fumacom',4)):
        actions[key]=clip(src,which)
        report.append((key,'PHASE',src,'clip_'+str(which),'fit'))
    write(out,'effects',actions)
    (HERE/'private').mkdir(mode=0o700,exist_ok=True)
    (HERE/'private/effects.tsv').write_text(''.join('\t'.join(map(str,r))+'\n' for r in report))
    print('effects original sheets',read.cache_info().currsize,'clips',clip.cache_info().currsize,
          dict(Counter(r[-1] for r in report)))

if __name__=='__main__':
    os.umask(0o077)
    export(*map(Path,sys.argv[1:]))
