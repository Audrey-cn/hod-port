"""Extract only identifiable boss missiles or airborne summons."""
from pathlib import Path
import os,sys
from export import sources,Local,Brau,mirror,anim,pack,check,extent
from PIL import Image

# For each stage use the local actor's own OPD sequence and original ticks.
# Last's face pieces have no flight clip, so action 2 is deliberately absent.
SEQUENCES={1:9,3:27,4:2,5:6,6:2,8:2,9:4,10:11}

def shots(data,target,dlc):
    files=sources(data,dlc)
    actions={}
    for stage in sorted([*SEQUENCES,7]):
        actor=(Brau if stage==3 else Local)(files[stage])
        if stage==7:
            # This beam cap is an unsequenced vertical OPD part.
            # The caller handles flight, so rotate to point toward +X.
            values=[(96,1)]
        else:
            values=anim(actor,SEQUENCES[stage])
        result=[]
        for k,dt in values:
            pic=actor.render(k)
            if stage==7:
                pic=(0,0,pic[2].transpose(Image.Transpose.ROTATE_270))
            elif stage not in (6,8):
                pic=mirror(pic)
            x,y,img=pic
            l,t,w,h=extent(pic)
            # Centre the visible pixels so even expanding chains stay on the
            # runtime projectile position. Keep all native sprite dimensions.
            result.append((dt,(x-l-w//2,y-t-h//2,img)))
        check(result,'no flight frames')
        actions[stage]=result
    target.mkdir(mode=0o700,parents=True,exist_ok=True)
    pack(target,'raidshot',actions)
    print('shot ticks',[(i,sum(t for t,_ in q)) for i,q in actions.items()])

if __name__=='__main__':
    os.umask(0o077)
    if len(sys.argv)!=4:raise SystemExit('usage: raid/shots.py data assets DLC')
    shots(*map(Path,sys.argv[1:]))
