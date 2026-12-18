"""Do the repeated SurfaceFlinger queries on-device. Check overlap of every consecutive ring."""
import sys,math,statistics as st,subprocess as sp,os,re,json
from pathlib import Path
n=sys.argv[1]
def adb(cmd):
 return sp.check_output(['adb','-s',os.environ['ANDROID_SERIAL'],'shell',cmd],text=True,timeout=65)
def blocks(text):
 b=[]
 for l in text.splitlines():
  row=l.split()
  if len(row)==1:
   assert int(row[0])>0
   b.append(set())
  elif len(row)==3:
   t=int(row[1])
   if 0<t<1<<62:b[-1].add(t)
  else:assert not row
 return b
def compute(text):
 b=blocks(text)
 assert b and all(b)
 shared=[len(u&v) for u,v in zip(b,b[1:])]
 print('rings',len(b),'gaps',sum(t==0 for t in shared),'min_overlap',min(shared))
 if not min(shared):return
 ts=sorted(t for t in set.union(*b) if t>=max(b[0]))
 ds=sorted((j-i)/1e6 for i,j in zip(ts,ts[1:]))
 print(json.dumps(dict(n=len(ds),seconds=sum(ds)/1000,fps=1000/st.mean(ds),p50=st.median(ds),p95=ds[math.ceil(len(ds)*.95)-1],p99=ds[math.ceil(len(ds)*.99)-1],worst=ds[-1],over25=sum(d>25 for d in ds),over40=sum(d>40 for d in ds))))
f=Path(n+'test.sf')
if '--read' in sys.argv:compute(f.read_text())
else:
 assert not f.exists()
 layer=max(re.findall(r'SurfaceView\[dev.audrey.hod.native19/dev.audrey.hod.native19.Game\]\(BLAST\)#\d+',adb('dumpsys SurfaceFlinger --list')),key=lambda k:int(k.split('#')[-1]))
 print(adb('dumpsys battery |grep -E "temperature|powered|level"; for i in 0 4 7; do cat /sys/devices/system/cpu/cpu$i/cpufreq/scaling_max_freq; done'),flush=True)
 raw=adb(f'for i in $(seq 26); do dumpsys SurfaceFlinger --latency "{layer}"; sleep 1;done')
 f.write_text(raw)
 compute(raw)
 if "--no-pss" in sys.argv:print(adb("dumpsys battery|grep temperature"))
 else:print(adb('dumpsys meminfo dev.audrey.hod.native19 |grep -E "Graphics|TOTAL PSS";dumpsys battery|grep temperature'))
