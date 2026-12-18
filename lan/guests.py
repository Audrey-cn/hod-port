"""Five independent clients for a six-seat room. Launch the driver first."""
from pathlib import Path
from contextlib import ExitStack
import os,re,subprocess as sp,sys,time,tempfile
os.chdir(Path(__file__).parent)
if len(sys.argv)!=4 or sys.argv[3]!="4" or not re.fullmatch(r"[0-9]{6}",sys.argv[2]):
    raise SystemExit("Expected host, six-digit room code and chapter 4")
peers=[]
pair=os.environ.get("LAN_PAIR")=="1"
def read(i):return (logs/f"guest-{i}.log").read_text()
def fail(message):
    for i,p in enumerate(peers,1):
        lines=read(i).splitlines()
        print("seat",i,"last",lines[-3:],flush=True)
    raise SystemExit(message)
def launch(i,files):
    command=['./private/lan-mac','join',*sys.argv[1:]]
    if i==1:command.extend(['--route','tapes/s3.guest.rle'])
    if pair and i in (4,5):command.extend(['--input','tapes/s3.pair.rle'])
    stream=files.enter_context((logs/f"guest-{i}.log").open('w'))
    p=sp.Popen(command,stdin=sp.DEVNULL,stdout=stream,stderr=sp.STDOUT)
    peers.append(p)
    deadline=time.monotonic()+12
    while f"lobby={i+1}/6 local_slot={i}\n" not in read(i):
        if p.poll()!=None or time.monotonic()>deadline:fail("wrong lobby size, rejected peer, occupied seat or timeout")
        time.sleep(.05)
    print("accepted seat",i,flush=True)
def verify():
    snapshots=[]
    for i,p in enumerate(peers,1):
        text=read(i)
        report=[s for s in text.splitlines() if s.startswith('tick=')]
        if p.returncode or 'state=cleared' not in text or not report or ' owner=1 awards=' not in report[-1]:fail('no consensus')
        award=report[-1].split(' awards=')[1].split(',')
        if len(award)!=6 or not all(int(x)>0 for x in award):fail("incomplete party reward")
        snapshots.append(report)
    if any(rows!=snapshots[0] for rows in snapshots):fail("world proof mismatch")
    if pair:
        rows=[s for s in snapshots[0] if "/dual" in s]
        if not rows or not all(re.search(r" p4=[^ ]+/dual(\d+)\+5/.+ p5=[^ ]+/dual\1\+4/",r) for r in rows):fail("missing dual crush")
        print("PASS dual crush",rows[0],flush=True)
    print("PASS five clients, matching checkpoints",len(snapshots[0]),flush=True)
    print(snapshots[0][-1],flush=True)
with ExitStack() as files:
    logs=Path(tempfile.mkdtemp(dir='private',prefix='guests-'))
    print("logs",logs,flush=True)
    try:
        for i in range(1,6):launch(i,files)
        deadline=time.monotonic()+110
        while any(p.poll() is None for p in peers):
            if time.monotonic()>deadline:fail("room timeout")
            if any(p.poll() not in (None,0) for p in peers):fail("peer failure")
            time.sleep(.2)
        verify()
    finally:
        for p in peers:
            if p.poll() is None:p.terminate();p.wait(timeout=2)
