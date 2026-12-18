"""Build only the trace variant. There is no external input path in the APK."""
import sys
from pathlib import Path
steps=0
for line in Path(sys.argv[1]).read_text().splitlines():
    row=line.split('#')[0].split()
    if not row:continue
    n,mask=map(int,row)
    steps+=n
    if not 0<n<=108000 or steps>108000 or mask<0 or mask&~4051:
        raise ValueError(line)
    print((str(mask)+',')*n)
