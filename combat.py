"""Build local collision tracks and action effects from the supplied loose data."""
from pathlib import Path
from functools import lru_cache
import sys,os
sys.path.insert(0,str(Path(__file__).resolve().parent/'actors'))
from export_actors import Actor,write,overlay,section,sequences,check
from ambient_data import enemies,opdboxes

class Common(Actor):
    @lru_cache(None)
    def page(self,i,bank):
        # COL mode 6 stores BGR components on a six-bit scale.
        check(self.col[8]==6,'common palette')
        b=self.col[32+bank*64:96+bank*64]
        colors=[]
        for j in range(16):
            blue,green,red,_=b[j*4:j*4+4]
            check(max(red,green,blue)<64,'bad common component')
            colors.extend((v<<2)|(v>>4) for v in (red,green,blue))
            colors.append(255 if j else 0)
        page=self.pages[i].copy()
        page.putpalette(bytes(colors),'RGBA')
        return page.convert('RGBA')

def track(src,idx):
    raw=src.read_bytes()
    boxes=opdboxes(section(raw,0x3c))
    seq=sequences(section(raw,0x44))[idx];t=0
    out=[]
    for k,n in seq:
        if n<=0:continue
        t+=n
        out.append('{%d,%s}'%(t,','.join(map(str,boxes[k] or (0,0,0,0)))))
    check(0<t<=65535,'bad duration')
    return '{'+','.join(out)+'}'

def generate(data,dest):
    src=data/'opd'
    sword=src/'weapon/wp/p_wp00.opd'
    zombie=src/'enemy/zombi/p_zombi.opd'
    soma=Actor(src/'player/soma/p_soma.opd')
    common=Common(src/'common/p_com00.opd')
    fx={}
    for i in (12,35,41,42,63):
        fx[i]=[(d,common.render(k)) for k,d in common.sequences[i] if d]
    weapon=Actor(sword).actions()[0]
    a=soma.actions()
    for i,dy in [(16,16),(18,0)]:
        fx[100+i]=overlay(a[i],[(d,(x,y+dy,img)) for d,(x,y,img) in weapon])
    write(dest,'combat',fx)
    rows=['constexpr int undeadHealth=%d;'%enemies(data)['zombi']]
    for k,p,n in [('weapon',sword,0),('rise',zombie,0),('walk',zombie,1),('vanish',zombie,2)]:
        rows.append('constexpr CollisionStep %s[]=%s;'%(k,track(p,n)))
    for k,v in fx.items():
        rows.append('constexpr int duration%d=%d;'%(k,sum(d for d,_ in v)))
    (dest.parent/'combat.inc').write_text('\n'.join(rows)+'\n')
if __name__=='__main__':
    os.umask(0o077)
    generate(Path(sys.argv[1]),Path(sys.argv[2]))
