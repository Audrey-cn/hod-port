"""Validate and bake the ten normal-difficulty arena input tapes for the QA build."""
from pathlib import Path
import re
import sys
base=Path(__file__).resolve().parents[1]/'private'
manifest=(base/'duels.log').read_text()
rows={}
for text in manifest.splitlines():
    v={k:int(a) for k,a in re.findall(r'(\w+)=(-?\d+)',text)}
    if v.get('hard')!=0 or 'chapter' not in v:continue
    stage=v['chapter']-1
    if stage in rows or stage<1 or stage>10:raise ValueError(text)
    data=[]
    for l in (base/f'duel-{stage}-0.rle').read_text().splitlines():
        line=l.split('#')[0].split()
        if not line:continue
        n,key=map(int,line)
        if not 0<n<=108000 or key&~4051 or len(data)+n>108000:raise ValueError(l)
        data+=[str(key)]*n
    if len(data)!=v['ticks'] or not data:raise ValueError(text)
    print('static constexpr unsigned D%d[]={%s};'%(stage,','.join(data)))
    rows[stage]='{%d,%d,%d,%d,D%d,std::size(D%d)}'%(v['hero'],v['weapon'],v['armor'],v['skill'],stage,stage)
print('static constexpr Tape duels[]={{},'+','.join(rows[i] for i in range(1,11))+'};')
