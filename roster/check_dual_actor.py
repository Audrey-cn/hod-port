"""Exercise the supplied P14 Soma actor DLL's original union state machine."""
import os
from io import BytesIO
from pathlib import Path
from struct import iter_unpack,pack,unpack
from hashlib import sha256
from zipfile import ZipFile
from elftools.elf.elffile import ELFFile
from unicorn import Uc, UC_ARCH_ARM64, UC_MODE_ARM
from check_channels import BASE,CTX,SP,CB,EXIT,TABLE,Oracle,INPUT

HASH='cb694a026ff2948e9f656ae99b1a23152c05ced1a60815167d369018045a55f3'
MACHINE,BODY,HEALTH=0x1000,0x2000,0x3000
class Module(Oracle):
    def load(self,name,digest,guestBase):
        apk=Path(os.environ.get('APK14', str(Path(__file__).resolve().parents[1]/'private/tools/p14/stage.apk')))
        with ZipFile(apk) as bundle:
            image=bundle.read(f'lib/arm64-v8a/libharmonyrecomp_{name}.so')
        assert sha256(image).hexdigest()==digest
        elf=ELFFile(BytesIO(image))
        self.vm=u=Uc(UC_ARCH_ARM64,UC_MODE_ARM)
        for start,size in ((0,0x100000),(CTX,0x1000),(SP-0x10000,0x10000),(EXIT,0x1000),
                           (CB,0x1000),(BASE,0x10000),(BASE+0x83092000,0x1000)):
            u.mem_map(start,size)
        for seg in elf.iter_segments():
            if seg['p_type']=='PT_LOAD':u.mem_write(seg['p_vaddr'],seg.data())
        # Recover guest->host entries from the AOT module's own mapping.
        self.pc={}
        for target,info,add in iter_unpack('<QQq',elf.get_section_by_name('.rela.dyn').data()):
            if info==1027:
                u.mem_write(target,pack('<Q',add))
                guest=unpack('<Q',u.mem_read(target-8,8))[0]
                if guestBase<=guest<guestBase+0x40000:self.pc[guest]=add
        sym=elf.get_section_by_name('.dynsym')
        start=elf.get_section_by_name('.plt')['sh_addr']+32
        for i,(_,info,_) in enumerate(iter_unpack('<QQq',elf.get_section_by_name('.rela.plt').data())):
            name=sym.get_symbol(info>>32).name
            if name=='_ZN3rex7runtime23ResolveIndirectFunctionEj':self.stub(start+i*16,name)
        for v in self.slots:
            self.put(TABLE+v,v)
            self.stub(CB+v,v)
class Actor(Module):
    slots=(52,148,168,344,500,536,576,620,652)
    def __init__(self):
        self.load('dllSoma',HASH,0x83090000)
        u=self.vm
        # Exact floats read at matching offsets in local base dllSoma.
        for off,v in [(8724,0),(8756,.3),(8800,.5),(8852,1),(8896,-1),(11796,10/3)]:
            u.mem_write(BASE+0x83090000+off,pack('>f',v))
        for h in (0x830ab1b0,0x830ab300,0x830ab720,0x830aa488,0x830ac380,0x830ac488):
            self.stub(self.pc[h],h)
        for p,v in [(MACHINE+4,BODY),(MACHINE+8,HEALTH),(MACHINE+12,INPUT),
                    (BODY,TABLE),(BODY+556,1)]:
            self.put(p,v)
        u.mem_write(BASE+BODY+564,pack('>f',1/60))
    def external(self,u,pc,size,name):
        def reg(i):return unpack('<I',u.mem_read(CTX+8*i,4))[0]
        def f(i):return unpack('<d',u.mem_read(CTX+0x150+8*i,8))[0]
        def result(n):u.mem_write(CTX,pack('<Q',n))
        if name in (168,0x830ab1b0,0x830ab300):result(0)
        elif name==652:result(0)
        elif name==576:result(self.hero)
        elif name==344:self.change.append(reg(4))
        elif name==500:self.lock=f(1)
        elif name==148:self.delta.append(f(1))
        elif name==620:
            for j,n in ((4,self.x),(5,200)):u.mem_write(BASE+reg(j),pack('>f',n))
        elif name==52:self.x=f(1)
        elif name==0x830ab720:self.shots.append((self.tick,reg(4),reg(5),reg(6),reg(7)))
        elif name==0x830ac380:self.sounds.append(reg(4))
        elif name==0x830ac488:self.cue.append(reg(4))
        elif name in (536,0x830aa488):pass
        else:super().external(u,pc,size,name)
    def check(self,lead,hero,partner,native):
        sid,cost,ticks,_,_,release,category,first,last,mode,cue=native
        self.x=100 if lead else 108
        self.hero=hero
        self.delta=[];self.shots=[];self.sounds=[];self.cue=[]
        def setup(u):
            for i,n in ((7,0 if lead else 1),(8,sid),(10,partner)):
                u.mem_write(CTX+8*i,pack('<Q',n))
            u.mem_write(CTX+0x158,pack('<4d',100 if lead else 124,200,ticks/60,cost))
        self.run(self.pc[0x830a5400],BODY,lead,registers=setup)
        self.run(self.pc[0x830a9eb8],MACHINE,0)
        assert self.delta==[-cost] and abs(self.lock*60-ticks)<.0001
        assert self.cue==([390] if lead else [])
        for t in range(1,51):
            self.tick=t
            self.run(self.pc[0x830aa078],MACHINE,0)
            if not lead:
                expect=108+(124-108)*min(t/18,1)**2
                assert abs(self.x-expect)<.0001,(t,self.x,expect)
            if self.shots:break
        assert self.sounds==[cue],self.sounds
        assert self.shots==[(release,sid,category,first if lead else last,mode)],self.shots
    def recover(self):
        self.put(BODY+88,HEALTH)
        for base in (100,300):
            for addition in (0,3,45):
                self.vm.mem_write(BASE+HEALTH+28,pack('>f',addition))
                self.put(HEALTH+4,0)
                self.put(HEALTH+308,1)
                self.run(self.pc[0x830a4718],BODY,0,base)
                self.run(self.pc[0x830a4b80],BODY,0)
                assert unpack('>f',self.vm.mem_read(BASE+HEALTH+4,4))[0]==base+addition
                assert not any(self.vm.mem_read(BASE+HEALTH+308,4))
    def request(self):
        self.change=[]
        self.put(INPUT,4097)
        self.put(MACHINE+20,4097)
        for _ in range(180):self.run(self.pc[0x830a9cd8],MACHINE,0)
        assert not self.change
        self.put(INPUT,0)
        self.run(self.pc[0x830a9cd8],MACHINE,0)
        assert not self.change
        self.put(INPUT,1)
        self.run(self.pc[0x830a9cd8],MACHINE,0)
        assert self.change==[1]
        self.run(self.pc[0x830a53f0],BODY,0)
        self.run(self.pc[0x830a9cd8],MACHINE,0)
        assert self.change==[1,35]

if __name__=='__main__':
    if not __debug__:raise RuntimeError('enable assertions')
    import subprocess
    actor=Actor()
    actor.request()
    pairs=subprocess.check_output([Path(__file__).parent/'private/check_dual']).splitlines()
    for row in pairs:
        a,b,*native=map(int,row.split())
        actor.check(1,a,b,native)
        actor.check(0,b,a,native)
    actor.recover()
    print('PASS P14 Soma HP base and bonus recovery cases=6')
    print('PASS P14 Soma request hold/release/new edge/accept, MP, interpolation and shot dispatches=288')
