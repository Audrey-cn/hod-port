"""Optional static-stage packing experiment. Never replaces the source layers.

The packed file requires a data texture with nearest sampling. Its alpha
channel encodes layer identity, so do not premultiply or blend it directly.
"""
import argparse
from pathlib import Path

import numpy as np
from PIL import Image


def pack(source, output):
    files = [source / (name + '.png') for name in ('bg', 'fg')]
    if output.resolve() in {f.resolve() for f in files}:
        raise ValueError('Keep the two reference images')
    with Image.open(files[0]) as bg, Image.open(files[1]) as fg:
        if (bg.size, bg.mode) != ((4320,2432), 'RGBA') or fg.size != bg.size or fg.mode != bg.mode:
            raise ValueError('Expected unmodified first-stage surfaces')
        b = np.asarray(bg)
        f = np.asarray(fg)
    for name, layer in [('bg', b), ('fg', f)]:
        a = layer[:,:,3]
        if np.any((a != 0) & (a != 255)):
            raise ValueError('Layer has fractional opacity')
        print(name, 'transparent', int((a == 0).sum()), 'opaque', int((a == 255).sum()))
    b_visible = b[:,:,3] != 0
    f_visible = f[:,:,3] != 0
    for label, region in [('stage', np.s_[:,:]), ('close', np.s_[2072:2432,80:720])]:
        print(label, 'overlap', round((b_visible & f_visible)[region].mean(),6),
              'holes', round((~b_visible & ~f_visible)[region].mean(),6))
    data = np.zeros_like(b)
    bg_only = b_visible & ~f_visible
    data[bg_only] = b[bg_only]
    data[:,:,3][bg_only] = 128
    data[f_visible] = f[f_visible]
    output.parent.mkdir(parents=True, exist_ok=True)
    Image.fromarray(data).save(output, format='PNG', compress_level=2)
    with Image.open(output) as packed:
        decoded = np.asarray(packed)
        near = decoded[:,:,3] == 255
        back = decoded[:,:,3] == 128
        empty = decoded[:,:,3] == 0
        if not (np.array_equal(f_visible, near) and np.array_equal(bg_only, back)
                and np.array_equal(~b_visible & ~f_visible, empty)):
            raise ValueError('Layer selector mismatch')
        if (not np.array_equal(f[near,:3], decoded[near,:3]) or
                not np.array_equal(b[back,:3], decoded[back,:3])):
            raise ValueError('Visible RGB mismatch')
    print('all visible RGB and layer tags verified, saved RGBA8 texture bytes', data.nbytes)


if __name__ == '__main__':
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('source', type=Path)
    ap.add_argument('output', type=Path)
    opt = ap.parse_args()
    pack(opt.source, opt.output)
