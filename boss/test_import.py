"""Check the Chapter 1 rig decoder against one original and seven malformed inputs."""
from pathlib import Path
import sys

from export_boss import rig


def verify(data):
    src = (data / 'opd/boss/fafni/j_fafni.jnt2').read_bytes()
    result = rig(src,63)
    assert all(' ' + name + '[]=' in result for name in
               ['joints','poses','contacts','drawOrder','keys','clips'])

    def replace(pos,value):
        return src[:pos] + bytes([value]) + src[pos+1:]

    bad = [
        src[:-1], src+b'\x00', replace(0,0), replace(52,1),  # truncation, padding, revision, cycle
        replace(133,63),   # first pose overrides with a missing sprite
        replace(13222,11), # duplicate draw layer
        replace(13236,0),  # zero duration
    ]
    for i,blob in enumerate(bad):
        try:
            rig(blob,63)
        except ValueError:
            continue
        raise AssertionError('invalid rig accepted at fixture %d' % i)
    print('JNT2 import passed, rejected %d malformed inputs' % len(bad))


if __name__ == '__main__':
    verify(Path(sys.argv[1]))
