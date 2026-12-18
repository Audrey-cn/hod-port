"""Merge the SET item keys with the seven prize sources, preserving USEI."""
import re
from pathlib import Path as P
root=P(__file__).resolve().parents[1]
out=root/'private'
extra=root/'roster/private'
def catalog(path):
    rows=path.read_text().splitlines()
    result={int(re.fullmatch(r'\{0x([\da-f]+),\d+,\d+\},',s)[1],16):s for s in rows}
    if len(result)!=len(rows):raise ValueError('duplicate raw id')
    return result
base=catalog(out/'catalog.inc')
allrows=catalog(extra/'extra.inc')
if len(allrows)!=632 or not base.keys()<=allrows.keys():raise ValueError('missing reward id')
allrows.update(base)
(out/'catalog.inc').write_text(''.join(s+'\n' for _,s in sorted(allrows.items())))
names=out/'assets/names.tsv'
labels={}
for f in [names,extra/'extra.tsv']:
    for row in f.read_text().splitlines():
        k,v=row.split('\t')
        if not v or labels.setdefault(int(k),v)!=v:raise ValueError('conflicting labels')
if len(labels)!=627:raise ValueError('missing title')
names.write_text(''.join(f'{k}\t{v}\n' for k,v in sorted(labels.items())))
print('Merged',len(allrows),'raw keys and',len(labels),'localized rows')
