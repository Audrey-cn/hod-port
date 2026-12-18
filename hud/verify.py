"""Software replay of status() geometry, with reference captures used only for measurement."""
import argparse
from pathlib import Path
import subprocess
import tempfile

import numpy as np
from PIL import Image


def screen(path):
    with Image.open(path) as src:
        if src.size!=(2400,1080):
            raise ValueError('Expected 2400 by 1080')
        return np.array(src.convert('RGB'),dtype='float32')[:200,240:2160]


def replay(path):
    here = Path(__file__).resolve().parent
    with tempfile.TemporaryDirectory(dir=here) as work:
        binary = Path(work)/'hudcheck'
        subprocess.run(['c++','-std=c++17','-O2',str(here/'check.cpp'),'-o',str(binary)],check=True)
        quads = subprocess.check_output([str(binary)]).splitlines()
    with Image.open(path) as src:
        tex = np.array(src,dtype='float32')
    tex[:,:,3] /= 255
    tex[:,:,:3] *= tex[:,:,3:]
    canvas = np.zeros((200,1920,4),dtype='float32')
    for line in quads:
        x,y,w,h,u,v,s,t,r,g,b = map(float,line.split())
        xx,yy = np.meshgrid(np.arange(max(0,int(np.ceil(x-.5))),int(np.ceil(x+w-.5))),
                            np.arange(max(0,int(np.ceil(y-.5))),int(np.ceil(y+h-.5))))
        fx = np.clip((xx+.5-x)*s/w+u-.5,0,tex.shape[1]-1)
        fy = np.clip((yy+.5-y)*t/h+v-.5,0,tex.shape[0]-1)
        i,j = np.floor(fx).astype(int),np.floor(fy).astype(int)
        dx,dy = (fx-i)[:,:,None],(fy-j)[:,:,None]
        q = (tex[j,i]*(1-dx)+tex[j,i+1]*dx)*(1-dy)+(tex[j+1,i]*(1-dx)+tex[j+1,i+1]*dx)*dy
        q[:,:,:3] *= (r,g,b)
        canvas[yy,xx] = q+canvas[yy,xx]*(1-q[:,:,3:])
    return canvas


def check(atlas, ref, old):
    sample = replay(atlas)
    reference = screen(ref)
    before = screen(old)
    errors = []
    for name,x,y,X,Y in [
            ('left frame',52,12,111,174),('portrait',112,35,165,121),('skull',174,29,212,110),
            ('hp/mp',213,50,282,111),('bars',288,64,496,97),
            ('timer frame and digits',1648,32,1848,100)]:
        box = np.s_[y:Y,x:X]
        mask = sample[box][:,:,3]>.95 if x<1600 else np.ones((Y-y,X-x),bool)
        def score(src):
            a,b = src[box][mask,:3].ravel(),reference[box][mask].ravel()
            return round(float(np.corrcoef(a,b)[0,1]),4),round(float(abs(a-b).mean()),2)
        new_score, new_err = score(sample)
        old_score, old_err = score(before)
        print(name,'corr',new_score,'MAE',new_err,'prior',old_score,old_err)
        if not (new_score>.90 and new_err<35):
            errors.append(name)
    if errors:
        raise ValueError('Reference mismatch in '+', '.join(errors))


if __name__=='__main__':
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('atlas', type=Path)
    ap.add_argument('reference', type=Path)
    ap.add_argument('previous', type=Path)
    args=ap.parse_args()
    check(args.atlas,args.reference,args.previous)
