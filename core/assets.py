"""Compare packaged PNG extents, animations, visibility and music against runtime limits."""
import json,struct,sys,zipfile,hashlib
from pathlib import Path
def audit(apk):
    with zipfile.ZipFile(apk) as z:
        names=z.namelist()
        assert len(names)==len(set(names)) and z.testzip() is None
        png={}
        for n in names:
            if not n.startswith('assets/') or not n.endswith('.png'):continue
            with z.open(n) as entry:
                data=entry.read(33)
            assert data[:16]==b'\x89PNG\r\n\x1a\n\0\0\0\rIHDR',n
            w,h=struct.unpack('>II',data[16:24])
            assert 0<w<=8192 and 0<h<=8192,n
            png[n[:-4]]=w,h
        clips=frames=maps=0
        for n in names:
            if not n.startswith('assets/') or not n.endswith('.txt'):continue
            rows=z.read(n).decode().splitlines()
            assert rows,n
            if n.endswith('visibility.txt'):
                maps+=1
                w,h=png[n[:-14]+'bg']
                assert (w,h)==png[n[:-14]+'fg']
                for row in rows:
                    layer,x,y,a,b=map(int,row.split())
                    assert layer in (0,1,2) and x>=0 and y>=0 and min(a,b)>0 and x+a<=w and y+b<=h,n
                continue
            w,h=png[n[:-4]]
            clips+=1
            for row in rows:
                action,t,x,y,a,b,dx,dy=map(int,row.split())
                assert 0<t<=100000 and min(x,y,a,b)>=0 and x+a<=w and y+b<=h,(n,row)
                frames+=1
        music=json.loads(z.read('assets/music.json'))
        for i,m in enumerate(music):
            assert m['index']==i and hashlib.sha256(z.read('assets/'+m['file'])).hexdigest()==m['sha256']
        assert len(music)==maps==11 and png['assets/portraits']==(576,432)
        assert sum(n.startswith('assets/cast') for n in png)==11
        print(f'png={len(png)} sheets={clips} frames={frames} maps={maps} field_tracks={len(music)} crc=PASS')
if __name__=='__main__':audit(Path(sys.argv[1]))
