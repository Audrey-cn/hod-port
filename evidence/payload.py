"""Verify an independent rebuild without relying on archive metadata or signing keys."""
import zipfile,hashlib,sys
from pathlib import Path
def files(path):
    with zipfile.ZipFile(path) as z:
        names=[s for s in z.namelist() if not s.startswith('META-INF/')]
        assert len(names)==len(set(names)) and z.testzip() is None
        return {s:hashlib.sha256(z.read(s)).hexdigest() for s in names}
if __name__=='__main__':
    ref=files(Path(sys.argv[1]))
    if len(sys.argv)>2:
        other=files(Path(sys.argv[2]))
        print('different', [s for s in sorted(set(ref)|set(other)) if ref.get(s)!=other.get(s)])
        assert ref==other
        print('Verified',len(ref),'files')
    else:
        for s in sorted(ref):
            print(ref[s],s)
