"""Offline camera alignment test. Only reads decoded layers and a reference."""
from pathlib import Path
import argparse

import numpy as np
from PIL import Image


def score(lhs, rhs):
    a = lhs.ravel().astype('float32')
    b = rhs.ravel().astype('float32')
    a -= a.mean()
    b -= b.mean()
    return float(np.sum(a*b)/np.sqrt(np.sum(a*a)*np.sum(b*b)+1e-6))


def measure(bg, fg, device, far=None):
    view = np.asarray(device.convert('RGB'))[0:1080, 240:2160]
    if view.shape != (1080, 1920, 3):
        raise ValueError('Expected the close-view capture with x offset 240')
    bounds = (80, 2072, 720, 2432)
    vf = view.astype('float32').mean(axis=-1)
    misses = []
    for name, raw, boxes in [
        ('bg', bg.crop(bounds), [(344,512,464,802), (1060,510,1180,725),
                                 (1040,465,1360,526), (731,556,815,775)]),
        ('fg', fg.crop(bounds), [(610,315,1570,407), (610,845,1570,898),
                                 (1201,903,1405,1049), (490,525,540,796)])
    ]:
        src = raw.convert('RGB').resize((1920,1080), Image.Resampling.NEAREST)
        im = np.asarray(src)
        flat = im.astype('float32').mean(axis=-1)
        for x, y, X, Y in boxes:
            best, dx, dy = max(
                (score(flat[y:Y,x:X], vf[y+j:Y+j,x+i:X+i]), i, j)
                for i in range(-10,11) for j in range(-10,11)
            )
            lhs = im[y:Y, x:X]
            rhs = view[y+dy:Y+dy, x+dx:X+dx]
            rgb = score(lhs,rhs)
            bgr = score(lhs[:,:,::-1],rhs)
            print(name, x, y, 'offset', dx, dy, 'luma', round(best,4),
                  'RGB', round(rgb,4), 'BGR', round(bgr,4))
            if dx or dy or best < 0.5 or rgb < bgr:
                misses.append((name, x, y))
    if far is not None:
        x, y = np.meshgrid(np.arange(166,309,2), np.arange(390,850,2))
        patch = np.asarray(device.convert('L'))[y, x+240]
        z = np.asarray(far.convert('L'))
        uv = score(patch, z[(y*2432)//1080, (x*3968)//1920])
        uniform = score(patch, z[(y*9)//4, (x*9)//4])
        print('far tree full-uv', round(uv,4), 'isotropic 2.25', round(uniform,4))
        if uv < .95 or uv < uniform:
            misses.append(('far',166,390))
    if misses:
        raise ValueError('Unmatched reference patches: '+str(misses))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ['bg', 'fg', 'reference']:
        parser.add_argument(key, type=Path)
    parser.add_argument('--far', type=Path)
    opt = parser.parse_args()
    with Image.open(opt.bg) as bg, Image.open(opt.fg) as fg, Image.open(opt.reference) as photo:
        if opt.far:
            with Image.open(opt.far) as far:
                measure(bg, fg, photo, far)
        else:
            measure(bg, fg, photo)
