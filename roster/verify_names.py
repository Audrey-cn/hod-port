"""Read the build outputs independently and match native IDs to item labels."""
from pathlib import Path
import re,sys

def verify(folder):
    table=Path(__file__).resolve().parent/'private/tables.inc'
    source=table.read_text()
    expected=set(range(0xd0000,0xd0040))
    for name in ('weapons','guards','skills'):
        section=source.split(' '+name+'[]={\n',1)[1].split('\n};',1)[0]
        expected.update(map(int,re.findall(r'^\{(\d+),',section,re.M)))
    pairs=(folder/'names.tsv').read_text(encoding='utf8').splitlines()
    items={int(k):v for k,v in (r.split('\t') for r in pairs)}
    expected.update(range(2221,2232))
    assert len(pairs)==len(items)==627 and expected==set(items)
    assert all(v and not v.isascii() and '\ufffd' not in v for v in items.values())
    for key,label in {56:'手斧',195:'波动剑',753:'燕尾服',1551:'飞刀',1674:'骷髅',
                       1852:'召唤魔灵',1869:'火球',2061:'烈焰刻印',2161:'圣炎',2215:'圣歌',
                       1568:'守护战钟',0xd0000:'高级药水'}.items():
        assert items[key]==label
    print('all native equipment, skill and USEI keys matched',len(items),'max title length',max(map(len,items.values())))
if __name__=='__main__':
    verify(Path(sys.argv[1]))
