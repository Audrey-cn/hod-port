"""Compile local SDK transport and verify native input over two connected loopback sockets."""
import argparse
import contextlib
import hashlib
import os
from pathlib import Path
import socket
import subprocess as sp

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
OUT = HERE / 'private'
os.umask(0o077)
OUT.mkdir(exist_ok=True)
args = argparse.ArgumentParser(description=__doc__)
args.add_argument('--sdk', type=Path, default=Path(os.getenv('REX_SDK', ROOT/'private/tools/rex-sdk')))
args.add_argument('--asan', action='store_true')
args.add_argument('--ndk', action='store_true', help='Also cross-compile the two-process peer (does not install)')
args.add_argument('--transport', action='store_true', help='Only check SDK transport, lockstep, and loadouts')
args.add_argument('--shared', action='store_true', help='Test a single authoritative cooperative world in each process')
args.add_argument('--battle',action='store_true',help='Test shared arena entry, simultaneous strikes, death and reward sharing')
args.add_argument('--quick', action='store_true', help='Only sample the first chapter')
a = args.parse_args()
if a.battle:a.shared=True
if a.shared and a.transport:args.error('choose one of --shared or --transport')
sdk = a.sdk.resolve(strict=True)
PINS = {
    'include/rex/platform.h': 'c540993525ba004aa943e3075edad40bd5c530e959177e8ad56093608ce55043',
    'src/system/xam/private_lan_crypto.cpp': '917a3456f2642a3522d6f5dffd5c735f462a82711d8939928ee3ec5cce9a4a35',
    'src/system/xam/private_lan_crypto.h': '7f43b1c620e9c260fa117c231c237fccfd45d46f1a62bce7eb836fa1e47c7141',
    'src/system/xam/portable_crypto.cpp': 'e7459398702c46243999d0d8c4549e68eab545ff19fbad9238b1f5b0257a0583',
    'src/system/xam/portable_crypto.h': '13ec00913d69208a79b921b15796570d5ec8c226ba1b80787c79b4dc53c50439',
    'src/system/xam/gameplay_datagram.cpp': '758ef7486c386b94ac8c6368e6721165c93c53f81dc6826e256d0505039254a8',
    'include/rex/system/xam/gameplay_datagram.h': '836aa75750bdfa5b3a0a6d6b38f75789ea8715f529b87cdb95093a85fc6f1429',
}
for path,expected in PINS.items():
    if hashlib.sha256((sdk/path).read_bytes()).hexdigest()!=expected:
        raise RuntimeError('SDK source mismatch: '+path)
print('SDK 6214e23 checked', len(PINS), 'files', flush=True)

def build(ndk):
    compiler='clang++'
    flags=['-std=c++20','-O2','-ffp-model=strict','-I'+str(sdk),'-I'+str(sdk/'include')]
    variant='-host'
    if ndk:
        directory=Path(os.getenv('ANDROID_NDK_HOME', Path.home()/'Library/Android/sdk/ndk/28.2.13676358'))
        prebuilt=os.getenv('NDK_PREBUILT', (os.uname().sysname.lower())+'-x86_64')
        compiler=str(Path(os.getenv('BIN',directory/'toolchains/llvm/prebuilt'/prebuilt/'bin'))/'aarch64-linux-android28-clang++')
        variant='-arm64'
    elif a.asan:
        flags+=['-fsanitize=address,undefined','-fno-sanitize-recover=all','-g']
        variant='-san'
    if a.shared:flags+=['-DHOD_SHARED=1']
    variant=('battle' if a.battle else 'transport' if a.transport else 'shared' if a.shared else 'replicas')+variant
    exe=OUT/variant
    if not ndk:
        check=OUT/(variant+'-check')
        sp.run([compiler,*flags,'-Wall','-Wextra','-Werror','check.cpp','-o',check],cwd=HERE,check=True)
        sp.run([check],check=True)
    sdkobj=OUT/(variant+'-sdk.o')
    sp.run([compiler,*flags,'-c','sdk.cpp','-o',sdkobj],cwd=HERE,check=True)
    files=['peer.cpp','battle.cpp' if a.battle else 'smoke.cpp' if a.transport else 'replicas.cpp']
    if not a.transport:
        files += ['../'+x for x in ('base/stage.cpp','topology/topology.cpp','topology/floors.cpp','actors/ambient.cpp','boss/boss.cpp')]
    linkflags=['-static-libstdc++','-Wl,-z,max-page-size=16384','-s'] if ndk else []
    sp.run([compiler,*flags,'-Wall','-Wextra','-Werror',*files,sdkobj,*linkflags,'-o',exe],cwd=HERE,check=True)
    print('built',variant, flush=True)
    return exe

def trial(exe,stage,hard,count,mismatch=False):
    with contextlib.ExitStack() as stack:
        pair=[stack.enter_context(socket.socket(socket.AF_INET,socket.SOCK_DGRAM)) for _ in range(2)]
        for s in pair:s.bind(('127.0.0.1',0))
        for i,s in enumerate(pair):s.connect(pair[1-i].getsockname())
        children=[]
        # Ephemeral test link supplied out of band; never logged or written.
        secret=os.urandom(48)
        try:
            for i,s in enumerate(pair):
                cmd=[str(exe),*map(str,(i,s.fileno(),stage,int(hard),count,int(mismatch)))]
                child=sp.Popen(cmd,cwd=HERE,env=dict(STAGE=str(ROOT/'private/assets'),LANG='C',PATH=os.environ['PATH']),
                               stdin=sp.PIPE,stdout=sp.PIPE,stderr=sp.PIPE,pass_fds=(s.fileno(),))
                children.append(child)
            for child in children:
                child.stdin.write(secret)
                child.stdin.close()
                child.stdin=None
            results=[p.communicate(timeout=8) for p in children]
            if any(c.returncode for c in children) or any(err for out,err in results):
                for out,err in results:print(out.decode(),err.decode())
                raise RuntimeError('peer failure')
            def parse(out):return dict(v.split('=',1) for v in out.decode().split())
            left,right=[parse(out) for out,err in results]
            if mismatch:
                if left!=right or left!={'mismatch_rejected':'1','steps':'0'}:raise RuntimeError('mismatch')
                print('peer mismatch rejected at tick 0',flush=True)
                return
            if left['digest']!=right['digest'] or left['steps']!=right['steps'] or (not a.battle and left['steps']!='240'):
                raise RuntimeError('state mismatch')
            if a.battle:
                for key,expected in [('stage',stage),('hard',int(hard)),('players',count),('shared',1),
                                     ('awards',count),('trigger',1),('owner',1)]:
                    if any(int(row[key])!=expected for row in (left,right)):raise RuntimeError('battle '+key)
                for key in ('receipt','simultaneous_tick','injected_finishes','replay'):
                    if left[key]!=right[key]:raise RuntimeError('mismatch '+key)
            elif not a.transport:
                for key,expected in [('stage',stage),('hard',int(hard)),('players',count),('shared',int(a.shared)),
                                     ('contested',int(a.shared and count==2 and stage==0 and not hard))]:
                    if any(int(row[key])!=expected for row in (left,right)):raise RuntimeError('unexpected '+key)
                if left['activations']!=right['activations']:raise RuntimeError('activation mismatch')
            for key in ('sent','opened','loss','resends','rejected'):
                left[key]=int(left[key])+int(right[key])
            print(' '.join(f'{k}={v}' for k,v in left.items()),flush=True)
        finally:
            for p in children:
                if p.poll() is None:p.kill()
                p.wait()

if __name__=='__main__':
    executable=build(False)
    trial(executable,0,False,2,True)
    if a.transport:
        trial(executable,0,False,6)
    else:
        for index in range(1 if a.quick else 11):
            for hard in (False,True):
                trial(executable,index,hard,6)
        trial(executable,0,False,2)
    if a.ndk:build(True)
