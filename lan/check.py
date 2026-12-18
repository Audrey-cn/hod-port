"""Localhost-only, independent production TCP peers. No ADB or remote hosts."""
from contextlib import contextmanager
import os, socket, struct, subprocess as sp, time, select
from pathlib import Path
os.chdir(Path(__file__).parent)
os.environ["STAGE"]=str(Path("../private/assets").resolve())
host="127.0.0.1"
probe="./private/probe"
fragment="./private/chunked"
def unused():
    with socket.socket() as s:
        s.bind((host,0))
        return s.getsockname()[1]
def launch(exe,role,port,mode,stage,hard):
    return sp.Popen([exe,role,str(port),mode,str(stage),str(hard)],text=True,stdout=sp.PIPE)
def read(p):
    text=p.communicate(timeout=20)[0].strip()
    assert not p.returncode,(p.args,p.returncode,text)
    return text
@contextmanager
def peer(*args):
    proc=launch(*args)
    try:yield proc
    finally:
        if proc.poll() is None:
            proc.terminate()
            proc.wait(timeout=3)
def test(mode,stage=0,hard=0,wrong=False):
    port=unused()
    with peer(probe,"host",port,mode,stage,hard) as a:
        assert select.select([a.stdout],[],[],5)[0] and a.stdout.readline().strip()=="listening"
        if wrong:
            for raw in [b'LN\x01',b'LN\x02\x01'+struct.pack('>I',0),b'LN\x01\x01'+struct.pack('>I',513)]:
                with socket.create_connection((host,port),timeout=1) as client:
                    client.sendall(raw)
            with peer(fragment,"join",port,"wrong",stage,hard) as bad:
                assert 'end=10 ticks=0' in read(bad)
            print("partial EOF, protocol mismatch, oversize, wrong code refused, listener recovered",flush=True)
        with peer(fragment if mode!='battle' or wrong else probe,"join",port,mode,stage,hard) as b:
            x,y=read(a),read(b)
            if mode=='battle':
                assert x==y and 'cleared=1 owner=1' in x,(x,y)
                print(x,flush=True)
            elif mode=='edges':
                assert x.splitlines()[0]==y and y.startswith('edge=1 digest='),(x,y)
                print("input stall, custom gear and held edge",y,flush=True)
            else:
                print(mode,x,y,flush=True)
sp.run([probe,'validate'],check=True)
test("battle",2,0,wrong=True)
for mode in ['content','desync','leave','edges','timeout']:test(mode)
for stage in range(11):
    for hard in (0,1):test("battle",stage,hard)
print("PASS 11 chapters x 2 difficulties, 44 verified awards plus fragmented run, mismatch, stall, exit and timeout",flush=True)
