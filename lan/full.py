"""Spawn two independent processes per tape, reconcile terminal world receipts."""
from pathlib import Path
import os, select, socket, sys, subprocess as sp
os.chdir(Path(__file__).parent)
os.environ['STAGE']=str(Path('../private/assets').resolve())
def run(stage,hard,follow,tape):
    with socket.socket() as sock:
        sock.bind(('127.0.0.1',0))
        port=sock.getsockname()[1]
    args=list(map(str,[port,stage,hard,follow,tape]))
    def launch(role):return sp.Popen(['./private/full',role,*args],stdout=sp.PIPE,text=True)
    procs=[]
    try:
        host=launch('host');procs.append(host)
        assert select.select([host.stdout],[],[],10)[0] and host.stdout.readline().strip()=='listening'
        guest=launch('join');procs.append(guest)
        lines=[p.communicate(timeout=95)[0].strip() for p in procs]
        assert lines[0] and lines[0]==lines[1],lines
        assert host.returncode==guest.returncode and host.returncode in (0,3)
        print(lines[0],flush=True)
        return host.returncode==0
    finally:
        for p in procs:
            if p.poll() is None:
                p.terminate();p.wait(timeout=3)
stages=[int(arg.lstrip('s')) for arg in sys.argv[1:]] or [1,2,0,3,4,5,6,7,8,9,10]
passed=0;missing=[];failed=[];followed=[]
for stage in stages:
    for hard in ([0,1] if stage==0 else [0]):
        tape=Path('../campaign/tapes/s%d.rle'%stage) if stage else Path('../route/'+('hard_' if hard else '')+'clear.rle')
        variant=Path('tapes/s%d.lan.rle'%stage)
        guest=Path('tapes/s%d.guest.rle'%stage)
        if os.getenv('LAN_GUEST_DRIVER') and os.getenv('LAN_CLASSIC_GUEST') and guest.exists():variant=guest
        if stage and variant.exists() and not os.getenv('LAN_ORIGINAL'):
            tape=variant
            print('using',tape,flush=True)
        if not tape.exists():
            print('s%d missing tape'%stage,flush=True);missing.append(stage);continue
        try:
            if run(stage,hard,0,tape):passed+=1
            elif run(stage,hard,1,tape):passed+=1;followed.append((stage,hard))
            else:failed.append((stage,hard))
        except Exception as exc:
            print('s%d error %r'%(stage,exc),flush=True);failed.append((stage,hard))
print('confirmed',passed,'follow',followed,'failed',failed,'missing',missing)
sys.exit(int(bool(failed or missing)))
