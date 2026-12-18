"""Offline verification of redacted receipts, input hashes and device samples."""
from pathlib import Path
from hashlib import sha256
import re
here=Path(__file__).resolve().parent
def log(name):return (here/(name+'.log')).read_text()
def val(line,key):
    return int(re.search(r'(?:^| )'+key+r'=(\d+)(?: |$)',line)[1])
def campaign():
    rows=log('campaign').splitlines()[:-1]
    assert len(rows)==10 and [val(x,'stage') for x in rows]==list(range(2,12))
    assert all(0<val(x,'fight')<val(x,'killed')<val(x,'gold') and val(x,'reward')>0 for x in rows)
    total=sum(val(x,'gold') for x in rows)
    phone=log('note26').splitlines()
    assert [s[8:] for s in phone if s.startswith('check26 stage=')]==rows
    assert any('PASS replay=10 saved=10' in line for line in phone)
    assert [line[6:] for line in phone if line.startswith('all26 ')]==log('all26').splitlines()[:3]
    assert 'PASS nine fusions' in log('all26')
    assert {val(line,'id') for line in phone if line.startswith('sp26 id=')}==set(range(9))
    assert 'sp26 rendered gl=0' in phone
    assert len(log('geometry26').splitlines())==18
    for row in log('geometry26').splitlines():
        assert val(row,'contact')>0 and val(row,'first')>=49
        if val(row,'id') in (2,5):assert val(row,'narrow_reject')>0
    print('9 unions, 3 matching six-seat trajectories, 18 geometry fixtures')
    assert 'party26 '+log('partyfinal').splitlines()[0] in phone
    assert 'PASS 6 TCP peers' in log('partyfinal') and 'release=3334' in log('partyfinal')
    print('single',total,'ticks, 10 ARM and Mac receipts, 6-player revival matches')
def rooms():
    expect={(i,0) for i in range(11)}|{(0,1)}
    for name,n in [('netdual',2),('six',6)]:
        rows=[s for s in log(name).splitlines() if re.match(r's\d+ ',s)]
        assert len(rows)==12 and {(int(s.split()[0][1:]),val(s,'hard')) for s in rows}==expect
        for row in rows:
            if n==6:
                assert val(row,'seats')==6 and val(row,'mask')==63 and val(row,'complete')==1
                assert val(row,'gold')==val(row,'tick')>val(row,'killed')>val(row,'engaged')>0
                items=re.findall(r'/item(\d+)',row)
            else:
                assert val(row,'cleared')==1 and val(row,'ticks')>val(row,'kill')>val(row,'engaged')>0
                items=re.search(r'awards=([\d,]+)',row)[1].split(',')
            assert len(items)==n and all(int(i)>0 for i in items)
        print(name,sum(val(row,'ticks' if n==2 else 'tick') for row in rows),'ticks,',n*len(rows),'rewards')
    small=log('rooms')
    assert 'dual45=163' in small and all(('mode=assist seats='+str(i)) in small for i in range(2,7))
    assert all('PASS aborted '+s in small for s in ['content','stall','drop'])
def session(tag):
    phone=log(tag+'-phone')
    frames=re.findall(r'tick=(\d+) hash=([a-f0-9]+)',phone)
    assert [int(n) for n,h in frames]==list(range(60,2691,60))+[2691]
    assert 'members=6 claimed=63' in phone
    assert 'room commit slot=0 stage=4 tick=2691 reward=852004 saved=2691' in phone
    rows=[]
    for i in range(1,6):
        text=log(tag+'-guest'+str(i))
        assert f'lobby=6/6 local_slot={i}' in text and 'state=cleared' in text
        remote=re.findall(r'^tick=(\d+) digest=([a-f0-9]+)',text,re.M)
        assert [(n,int(h,16)) for n,h in remote]==[(n,int(h,16)) for n,h in frames]
        rows.append([s for s in text.splitlines() if s.startswith('tick=')])
    assert all(row==rows[0] for row in rows)
    assert '/mp40/swing0/dual8+5/' in rows[0][2] and '/mp40/swing0/dual8+4/' in rows[0][2]
    assert 'owner=1 awards=852004,262336,196717,393221,851968,196651' in rows[0][-1]
    assert 'mode=dual ' in log('rooms') and 'digest='+frames[-1][1] in log('rooms')
    def when(s):return float(re.search(r'^([0-9.]+) room state='+str(s)+' members=6/6$',phone,re.M)[1])
    dt=when(7)-when(6)
    ts=[when(6)]+list(map(float,re.findall(r'^([0-9.]+) room stage=4 ',phone,re.M)))
    print(tag,'6 peers',len(frames),'matching hashes',frames[-1][1],'s',round(dt,3),'ticks/s',round(2691/dt,3),
          'speed',round(2691/(60*dt),4),'longest 60 ticks',round(max(b-a for a,b in zip(ts,ts[1:])),3))
    timing=next(line for line in phone.splitlines() if 'room timing' in line)
    assert val(timing,'ticks')==val(timing,'turns')==2691
    assert all(val(log(tag+'-guest'+str(i)).splitlines()[-1],'turns')==2691 for i in range(1,6))
    print('host peak_debt',val(timing,'peak_debt'),'simulation_us/tick',round(val(timing,'sim_us')/2691,2),'peak_gap_ms',val(timing,'max_gap_us')/1000)
    return rows[0]
def utilization():
    lines=(here/'wifi26.cpu').read_text().splitlines()
    assert len(lines)==67
    hz=int(lines[0]);t=list(map(float,lines[1::3]))
    c=[sum(map(int,line.split())) for line in lines[2::3]]
    g=[list(map(int,line.split())) for line in lines[3::3]][1:]
    elapsed=t[-1]-t[0];busy,total=map(sum,zip(*g))
    print('wifi26 CPU window',round(elapsed,3),'s cpu_1core_pct',round(100*(c[-1]-c[0])/hz/elapsed,2),'gpu_device_pct',round(100*busy/total,2))
if __name__=='__main__':
    if not __debug__:raise RuntimeError('enable assertions')
    for line in log('inputs').splitlines():
        digest,f=line.split('  ',1)
        assert sha256((here.parent/f).read_bytes()).hexdigest()==digest
    campaign();rooms()
    assert session('wifi26')==session('plain26')==session('early-wifi26')==session('early-plain26')
    utilization()
    trials=[s for s in log('latency26').splitlines() if s.startswith('slot=')]
    assert len(trials)==36 and len({line.split('digest=')[-1] for line in trials})==1
    assert len(log('stalls26').splitlines())==4 and log('stalls26').count('PASS aborted stall processes 6')==4
    for test in ['region','ryu','swarm','fc','fire','rail','gate','dual']:
        assert 'PASS' in log(test+'26') and 'skipped' not in log(test+'26')
    assert len(log('regress26').splitlines())==11 and all(s.endswith(' PASS') for s in log('regress26').splitlines())
    assert 'different []' in log('rebuild') and 'Verified 364 files' in log('rebuild')
    assert all('PASS' in line for line in log('network-final').splitlines()) and len(log('network-final').splitlines())==7
    assert log('prior-installed').splitlines()[1]==log('installed').splitlines()[1]
    for tag in ('wifi26','plain26'):
        starts=[val(log(tag+'-guest'+str(k)).splitlines()[-1],'first_debt') for k in range(1,6)]
        print(tag,'guest queued samples through tick 60',starts)
    print('PASS')
