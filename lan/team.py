"""Independent localhost processes using gameplay inputs only."""
import socket,subprocess as sp,sys,os,select,time
from pathlib import Path
os.chdir(Path(__file__).parent)
os.environ["STAGE"]=str(Path("../private/assets").resolve())
def run(stage=3,count=6,mode="idle",driver=1,hard=0,tape=None,preleave=False):
    if tape is None:
        tape=Path("../campaign/tapes/s%d.rle"%stage) if stage else Path("../route/"+("hard_" if hard else "")+"clear.rle")
        for variant in [Path('tapes/s%d.lan.rle'%stage),Path('tapes/s%d.guest.rle'%stage) if driver else None, Path('tapes/s%d.team%d-d%d.rle'%(stage,count,driver))]:
            if variant and variant.exists():tape=variant
    assert tape.exists(),tape
    with socket.socket() as tmp:
        tmp.bind(('127.0.0.1',0))
        port=tmp.getsockname()[1]
    procs=[]
    def launch(i):
        proc=sp.Popen([str(x) for x in ('./private/team',i,count,port,stage,hard,mode,driver,tape)],text=True,stdout=sp.PIPE)
        procs.append(proc)
        if i+1<count:
            assert select.select([proc.stdout],[],[],5)[0],(i,'lobby timeout')
            s=proc.stdout.readline().strip()
            assert s==f'lobby {i+1}/{count} slot={i}',(i,s)
        return proc
    failures=mode in ('content','drop','stall')
    try:
        for i in range(count):
            if preleave and i==2:
                gone=launch(i)
                gone.terminate();gone.wait(timeout=2)
                procs.remove(gone)
                time.sleep(.12)
            launch(i)
        rows=[]
        for p in procs:
            lines=p.communicate(timeout=125)[0].strip().splitlines()
            assert lines,(p.args,p.returncode)
            rows.append(lines[-1])
        if failures:
            assert all(p.returncode==0 for p in procs) and all(s.startswith('aborted mode='+mode) for s in rows),rows
            print('PASS aborted',mode,'processes',count,flush=True)
        else:
            assert not any(p.returncode for p in procs) and len(set(rows))==1 and " complete=1 " in rows[0],[(p.returncode,r)for p,r in zip(procs,rows)]
            print(rows[0],flush=True)
    finally:
        for p in procs:
            if p.poll() is None:p.terminate();p.wait(timeout=2)
if __name__=="__main__":
    if not __debug__:raise RuntimeError('enable assertions')
    if len(sys.argv)==1 or sys.argv[1]=='quick':
        run(preleave=True)
        for n in range(2,7):run(count=n,mode="assist",driver=0)
        run(mode='roles',driver=0)
        run(mode='dual')
        for m in ('content','drop','stall'):run(mode=m,driver=0)
        print("PASS 2..6 players, guest awards, diverse heroes, lobby replacement, interrupted sessions",flush=True)
    elif sys.argv[1:]==["all"]:
        for i in range(11):
            run(stage=i,driver=int(i==3))
        run(stage=0,driver=0,hard=1)
        print("PASS 11 normal plus first hard, 6 peers, 72 awards",flush=True)
    else:
        for i in sys.argv[1:]:
            run(stage=int(i),count=int(os.getenv("TEAM_COUNT","6")),mode=os.getenv("TEAM_MODE","idle"),driver=int(os.getenv("TEAM_DRIVER","1" if i=="3" else "0")))
