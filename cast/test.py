"""Local regressions. All generated assets stay under cast/private/."""
import tempfile
import unittest
from pathlib import Path
from PIL import Image
from export import HERE, layer, write
from check_atlas import verify_atlas


class Overlay(unittest.TestCase):
    def test_split(self):
        zero = (0, None)
        self.assertEqual(layer([zero,(2,'a'),zero], [zero,(1,'b'),(3,'c')], tuple),
                         [(1,('a','b')),(1,('a','c')),(2,('a','c'))])
        self.assertEqual(layer([(1,'a'), (2,'b')], [(1,'c')], tuple),
                         [(1,('a','c')), (2,'b')])
        self.assertEqual(layer([(3,'a')], [], tuple), [(3,'a')])
        with self.assertRaises(ValueError):
            layer([zero], [(2,'b')], tuple)
        with self.assertRaises(ValueError):
            layer([(3,'a')], [(-1,'b')], tuple)

    def test_pixels(self):
        (HERE/'private').mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(dir=HERE/'private') as folder:
            path=Path(folder)
            sprite=Image.new('RGBA',(4,6))
            sprite.putpixel((1,2),(101,110,120,255))
            pose=(-3,-4,sprite)
            frames={3:[(1,pose),(2,pose)]}
            write(path,'mock',frames)
            self.assertEqual(verify_atlas(path,'mock',frames),2)
            metadata=path/'mock.txt'
            original=metadata.read_text()
            for field in (1,2,6):
                row=original.splitlines()[0].split()
                row[field]='0'
                metadata.write_text(' '.join(row)+'\n'+original.splitlines()[1]+'\n')
                with self.assertRaises(ValueError):
                    verify_atlas(path,'mock',frames)
            metadata.write_text(original)
            u,v=map(int,original.splitlines()[0].split()[2:4])
            with Image.open(path/'mock.png') as source:
                atlas=source.copy()
            for point in ((u-1,v),(u,v)):
                corrupt=atlas.copy()
                corrupt.putpixel(point,(5,10,15,255))
                corrupt.save(path/'mock.png')
                with self.assertRaises(ValueError):
                    verify_atlas(path,'mock',frames)

if __name__=='__main__':
    unittest.main()
