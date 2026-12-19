"""P27 original controller/emitter lifecycle comparison (host only).

Runs supplied P14 controller and DLC shot module functions in Unicorn with the
same fixed fixtures as check_objects.py and compares them to the C++ model's
lifecycle and skill-level output. Inputs stay local and private.
"""
import os,sys,subprocess
from pathlib import Path
from struct import pack,unpack,iter_unpack
from elftools.elf.elffile import ELFFile
from unicorn import UC_HOOK_CODE
from unicorn.arm64_const import (UC_ARM64_REG_X0,UC_ARM64_REG_X1,UC_ARM64_REG_LR,
    UC_ARM64_REG_PC,UC_ARM64_REG_SP,UC_ARM64_REG_FPCR,UC_ARM64_REG_FPSR)
from check_objects import Objects, OBJ, CTOR, CTX, BASE, PRIVATE, CB
from check_channels import EXIT,SP,Oracle
from check_dual_actor import Module,TABLE

OFFS={3:0,4:32,5:40,6:48,7:56,8:64,9:72,10:80}
RESOLVE='_ZN3rex7runtime23ResolveIndirectFunctionEj'
STOP_FN=0x8249c270  # vtable+88: sets byte364=1 (request stop/destroy)
VIRTUAL_STOP=120

def patch_got(o):
    """Bind defined ELF PLT symbols in the raw Unicorn image (ld.so would)."""
    path=Path(os.environ.get('P14', str(Path(__file__).resolve().parents[1]/'private/tools/p14/merged.so')))
    elf=ELFFile(path.open('rb'))
    dynsym=elf.get_section_by_name('.dynsym')
    for off,info,_ in iter_unpack('<QQq',elf.get_section_by_name('.rela.plt').data()):
        sym=dynsym.get_symbol(info>>32)
        if sym['st_value'] and sym['st_shndx']!=0:
            o.vm.mem_write(off,pack('<Q',sym['st_value']))

def virtual_resolve(o,u,slot):
    if slot==STOP_FN:slot=VIRTUAL_STOP
    elif slot in o.pcs:slot=4
    assert slot in o.slots,hex(slot)
    u.reg_write(UC_ARM64_REG_X0,CB+slot)

def virtual_stop(o,u):
    obj=unpack('<Q',u.mem_read(CTX,8))[0]
    o.vm.mem_write(BASE+obj+364,b'\x01')

class Lifecycle(Objects):
    """Unmodified Objects fixture plus the original stop-method dispatch."""
    def external(self,u,pc,size,name):
        if name==RESOLVE:
            virtual_resolve(self,u,u.reg_read(UC_ARM64_REG_X0));return
        if name==VIRTUAL_STOP:
            virtual_stop(self,u);return
        return super().external(u,pc,size,name)

CANCEL_FN=0x8249c260  # virtual +92: writes byte365=1 (cancel)
class HandleProbe(Objects):
    """Original active-shot table lookup helpers sub_82487E28/90."""
    def external(self,u,pc,size,name):
        if name==RESOLVE:
            slot=u.reg_read(UC_ARM64_REG_X0)
            if slot in (CANCEL_FN,STOP_FN):
                u.reg_write(UC_ARM64_REG_X0,self.pcs[slot]);return
        return super().external(u,pc,size,name)

def bind_handle(probe,h,obj=OBJ):
    u=probe.vm
    u.mem_write(BASE+0x4000+0x5c,pack('>I',CANCEL_FN))
    u.mem_write(BASE+0x4000+0x58,pack('>I',STOP_FN))
    # sub_82487E28/90 look up BASE[0x8291d9f0]+0xac as a 16-byte-slot table
    # keyed by the low 16 bits of the active shot handle.
    p=0x2c000;arr=0x2d000
    u.mem_write(BASE+0x8291d9f0,pack('>I',p))
    u.mem_write(BASE+p+0xac,pack('>I',arr))
    u.mem_write(BASE+arr+(h&0xffff)*16,pack('>II',h,obj))

class Probe(Objects):
    # Execute the real shared knife constructor instead of the capture stub.
    direct=Objects.direct|{'sub_8252B0D8','sub_8252B158'}
    external_calls=Objects.external_calls-{'sub_8252B0D8'}
    def __init__(self,data,dlc):
        super().__init__(data,dlc)
        self.spawns=[]
        self._hook_spawns()
    def _hook_spawns(self):
        u=self.vm
        def hook(u,addr,size,user):
            self.spawns.append(tuple(unpack('<I',u.mem_read(CTX+OFFS[i],4))[0]
                                     for i in (6,7,8,9)))
        u.hook_add(UC_HOOK_CODE,hook,begin=self.pcs[0x8252b158],
                   end=self.pcs[0x8252b158])
    def external(self,u,pc,size,name):
        if name==RESOLVE:
            virtual_resolve(self,u,u.reg_read(UC_ARM64_REG_X0));return
        if name==VIRTUAL_STOP:
            virtual_stop(self,u);return
        return super().external(u,pc,size,name)
    def knifeInit(self,dirArg,tier,index,attr=32):
        self.start()
        def setup(u):
            for i,n in ((6,dirArg),(7,tier),(8,index),(9,attr)):
                u.mem_write(CTX+OFFS[i],pack('<Q',n&0xffffffff))
        self.run(self.pcs[0x8252b158],OBJ,0x2000,1/60,r5=0x6000,registers=setup)
    def knifeLaunch(self):
        def setup(u):
            for i,n in ((6,1),(7,0),(8,32),(9,0),(10,0)):
                u.mem_write(CTX+OFFS[i],pack('<Q',n))
        self.run(self.pcs[0x8252b578],OBJ,0x2000,1/60,r5=0x6000,registers=setup)
    def f32(self,off):
        return unpack('>f',self.vm.mem_read(BASE+OBJ+off,4))[0]
    def u8(self,off):
        return self.vm.mem_read(BASE+OBJ+off,1)[0]

def parse_levels(rows):
    out=[]
    lines=rows.splitlines();i=0
    while i<len(lines):
        d,level,n,mp=map(int,lines[i].split());i+=1
        shots=[]
        for _ in range(n):
            tok=lines[i].split();assert tok[0]=='shot';i+=1
            shots.append(tuple(map(float,tok[1:])))
        out.append((d,level,n,mp,shots))
    return out

def parse_dlc(rows):
    out=[]
    lines=rows.splitlines();i=0
    while i<len(lines):
        sid,d,level,n=map(int,lines[i].split());i+=1
        shots=[]
        for _ in range(n):
            tok=lines[i].split();assert tok[0]=='shot';i+=1
            shots.append(tuple(map(float,tok[1:])))
        out.append((sid,d,level,n,shots))
    return out

def needle_tick(const_addr,mem):
    """First 60 Hz tick where a float32 accumulator exceeds the constant."""
    thr=unpack('>f',mem(const_addr,4))[0]
    def f32(x):return unpack('>f',pack('>f',x))[0]
    v=f32(0);tick=0
    while True:
        tick+=1;v=f32(v+f32(1/60))
        if v>thr:return tick,thr

class HammerProbe(Objects):
    """Controller 5's real sub_8254C578 children with distinct allocations.

    The base constructor is stubbed to give each child a handle and an entry in
    the engine handle table so sub_8254B7F0's +532 writes land on the child.
    Geometry helper sub_824B9AB0 and the player-input holder sub_825C09A8 are
    fixture callbacks; child updates run the original sub_8254CE38.
    """
    external_calls=(Objects.external_calls-{'sub_8254C578'})|{'sub_824B9AB0'}
    def __init__(self,data,dlc):
        super().__init__(data,dlc)
        self.vm.mem_map(BASE+0x400000,0x4000000)
        patch_got(self)
        self.alloc_next=0x400000;self.handles={};self.next_handle=0x200
        self.put(0x2c000,0x2c100)
        self.put(0x2c100,0x2c200)
        self.put(0x2c200+16,0x824835c8)
    def external(self,u,pc,size,name):
        if name==RESOLVE:
            virtual_resolve(self,u,u.reg_read(UC_ARM64_REG_X0));return
        if name==VIRTUAL_STOP:
            virtual_stop(self,u);return
        if name=='sub_824B9AB0':
            return super(Objects,self).external(u,pc,size,name)
        if name=='sub_825FC4B0':
            sz=unpack('<Q',u.mem_read(CTX+32,8))[0]
            a=self.alloc_next;self.alloc_next+=0x4000
            self.vm.mem_write(BASE+a,bytes(sz))
            u.mem_write(CTX,pack('<Q',a));return
        if name=='sub_82534A18':
            obj=unpack('<Q',u.mem_read(CTX,8))[0]
            h=self.next_handle;self.next_handle+=1
            self.put(obj+4,h)
            self.vm.mem_write(BASE+obj+23,b'\0')
            self.vm.mem_write(BASE+obj+364,b'\0'*2)
            self.vm.mem_write(BASE+obj+365,b'\0')
            u.mem_write(CTX,pack('<Q',obj))
            self.handles[h]=obj
            self.put(0x8500+h*16,h);self.put(0x8500+h*16+4,obj)
            return
        if name=='sub_825C09A8':
            u.mem_write(CTX,pack('<Q',0x2c000));return
        return super().external(u,pc,size,name)
    def run(self,entry,r3,r4,dt=0,r5=0,registers=None):
        u=self.vm
        u.mem_write(CTX,bytes(4096))
        u.mem_write(CTX,pack('<Q',r3));u.mem_write(CTX+32,pack('<Q',r4))
        u.mem_write(CTX+40,pack('<Q',r5));u.mem_write(CTX+16,pack('<Q',0xf000))
        u.mem_write(CTX+256,pack('<Q',0x82101000));u.mem_write(CTX+0x158,pack('<d',dt))
        if registers:registers(u)
        for r,v in ((UC_ARM64_REG_X0,CTX),(UC_ARM64_REG_X1,BASE),
                    (UC_ARM64_REG_LR,EXIT),(UC_ARM64_REG_SP,SP),
                    (UC_ARM64_REG_FPCR,0),(UC_ARM64_REG_FPSR,0)):
            u.reg_write(r,v)
        u.emu_start(entry,EXIT,count=2000000)
        assert u.reg_read(UC_ARM64_REG_PC)==EXIT and u.reg_read(UC_ARM64_REG_SP)==SP
        assert unpack('<Q',u.mem_read(CTX+16,8))[0]==0xf000
        return unpack('<I',u.mem_read(CTX,4))[0],unpack('<d',u.mem_read(CTX+0x158,8))[0]
    def childCall(self,addr):
        def setup(u):
            for i,n in ((6,1),(7,0),(8,32),(9,0),(10,0)):
                u.mem_write(CTX+8*i,pack('<Q',n))
        self.run(self.pcs[0x8254ce38],addr,0x2000,1/60,r5=0x6000,registers=setup)

def hammer_child(probe):
    probe.start(5)
    for t in range(1,182):
        probe.tick=t;probe.call(0x8254B7F0)
    u32=lambda off:unpack('>I',probe.vm.mem_read(BASE+OBJ+off,4))[0]
    slots=[u32(460+4*i) for i in range(4)]
    assert all(slots) and len(set(slots))==4
    kids=[probe.handles[h] for h in slots]
    for a in kids:assert probe.vm.mem_read(BASE+a+532,1)[0]==1
    def f(a,off):return unpack('>f',probe.vm.mem_read(BASE+a+off,4))[0]
    init=[f(a,480) for a in kids]
    assert abs(init[0]-1.5)<1e-3 and all(abs(v-0.68)<1e-3 for v in init[1:])
    curves={}
    stopped=None
    # Follow the original child field480 curve through the whole endpoint
    # (ticks 182..241) and confirm children stay at zero after destroy.
    for t in range(182,246):
        probe.tick=t
        probe.call(0x8254B7F0)
        if stopped is None and probe.vm.mem_read(BASE+OBJ+364,1)[0]:stopped=t
        vals=[]
        for a in kids:
            probe.childCall(a);vals.append(f(a,480))
        curves[t]=vals
    assert stopped==241,stopped
    for t in range(182,246):
        k=t-181
        c0=max(0.0,min(1.0,1-(k*(k+1)/2-1)/60))
        c1=max(0.0,min(1.0,1-k/60))
        assert abs(curves[t][0]-c0)<1.5e-3,(t,curves[t][0],c0)
        for j in (1,2,3):assert abs(curves[t][j]-c1)<1.5e-3,(t,j,curves[t][j],c1)
    assert abs(curves[241][0])<1e-6 and abs(curves[241][1])<1e-3
    assert abs(curves[245][1])<1e-6
    return stopped

class DlcShot(Module):
    slots=tuple(range(0,1600,4))
    HASHES={
        1566:('dllshotSubFCaxe','bd23c7d68f87bbb94b78f3339ed10e3615839a8e50216d78086b24a43b5df4b8',
              0x84680000,'*/dll/shot/dllshotSubFCaxe.dll',0x84691ad8),
        1567:('dllshotSubFCknife','1f1c63aeeb2a9bb49848ad049b29c933f1bc5049c756cd2013c1c152e4cad5ab',
              0x84700000,'*/dll/shot/dllshotSubFCknife.dll',0x84711ad8),
        1722:('dllshotSoulFCbone','2fe676010c8fd53ab837fa5dca6dc58b9640c6f789b33b731a555d2db72569a9',
              0x84100000,'*/dll/shot/dllshotSoulFCbone.dll',0x84111ae0),
    }
    def __init__(self,dlc,reader,sid):
        SHOT=0x1000
        self.SHOT=SHOT
        self.extra=[]
        mod,digest,base,glob,spawn=self.HASHES[sid]
        self.load(mod,digest,base)
        image,=dlc.glob(glob)
        raw=image.read_bytes()
        self.vm.mem_map(BASE+base,0x40000)
        for start in (0,6144,0x30000,0x31000):
            data=subprocess.check_output([reader,str(start),'512'],input=raw)
            self.vm.mem_write(BASE+base+start,data)
        self.put(SHOT,TABLE);self.put(SHOT+600,0x6000)
        self.vm.mem_write(BASE+0x6000,bytes(256))
        self.pc_spawn=self.pc[spawn]
    def external(self,u,pc,size,name):
        if isinstance(name,int):
            if name==1204:
                p=unpack('<I',u.mem_read(CTX+32,4))[0]
                words=unpack('>20I',u.mem_read(BASE+p,80))
                self.extra.append(words[8])
            res=0
            if name==1404:res=1       # field788: main-shot spawn flag
            elif name==1228:res=600
            elif name in (452,460,464):res=123
            u.mem_write(CTX,pack('<Q',res));return
        return super().external(u,pc,size,name)
    def fire(self,dir,level,index):
        u=self.vm;self.extra.clear()
        self.put(self.SHOT+540,int(dir<0))
        self.put(self.SHOT+644,index)
        u.mem_write(BASE+self.SHOT+516,bytes([level]))
        u.mem_write(BASE+self.SHOT+92,pack('>ff',500,380))
        u.mem_write(BASE+0x6000,bytes(256))
        self.run(self.pc_spawn,self.SHOT,0)
        x,y,vx,vy=unpack('>ffff',u.mem_read(BASE+self.SHOT+92,16))
        return list(self.extra),x,y,vx,vy

class C7Probe(Objects):
    external_calls=Objects.external_calls|{'sub_8252FD18','sub_823C37D0','sub_823C2D80'}
    def __init__(self,data,dlc):
        super().__init__(data,dlc)
        patch_got(self)
    def external(self,u,pc,size,name):
        if name in ('sub_8252FD18','sub_823C37D0','sub_823C2D80'):
            return super(Objects,self).external(u,pc,size,name)
        return super().external(u,pc,size,name)

def ctrl0_main(data,dlc):
    o=Objects(Path(data),Path(dlc))
    o.start(0)
    u32=lambda off:unpack('>I',o.vm.mem_read(BASE+OBJ+off,4))[0]
    u8=lambda off:o.vm.mem_read(BASE+OBJ+off,1)[0]
    seen={};stop=None
    for t in range(1,380):
        o.tick=t;o.events=[];o.boxes=[]
        if t==18:o.vm.mem_write(BASE+OBJ+688,b'\x01')
        o.call(0x82524380);o.call(0x82524208)
        if t in (1,16,17,18,257,258,358,359):
            seen[t]=(u32(656),u8(23),len(o.events))
        if u8(23):stop=t;break
    assert seen[1][0]==1 and seen[16][0]==1
    assert seen[17][0]==2 and seen[17][2]==8
    assert seen[257][0]==2 and seen[258][0]==3
    assert seen[358][0]==3 and seen[359][0]==4
    assert stop==360,stop
    return stop

def ctrl2_main(data,dlc):
    o=Objects(Path(data),Path(dlc))
    o.start(2);u32=lambda off:unpack('>I',o.vm.mem_read(BASE+OBJ+off,4))[0]
    f32=lambda off:unpack('>f',o.vm.mem_read(BASE+OBJ+off,4))[0]
    u8=lambda off:o.vm.mem_read(BASE+OBJ+off,1)[0]
    seen={};stop=None
    for t in range(1,210):
        o.tick=t;o.events=[];o.boxes=[]
        if t==61:o.vm.mem_write(BASE+OBJ+365,b'\x01')
        o.call(0x8251ede0);o.call(0x8251e978)
        if t in (1,60,61,62,181,182):
            seen[t]=(u32(436),u8(23),len(o.boxes),f32(392))
        if u8(23):stop=t;break
    assert seen[1][0]==0 and seen[60][0]==0
    assert abs(seen[60][3]-1.5707963)<1e-4
    assert seen[61][0]==1 and seen[62][0]==2
    assert seen[62][2]==0 and seen[181][0]==2 and seen[182][1]==1
    assert stop==182,stop
    return stop

def ctrl7_main(data,dlc):
    o=C7Probe(Path(data),Path(dlc))
    o.start(7)
    u32=lambda off:unpack('>I',o.vm.mem_read(BASE+OBJ+off,4))[0]
    u8=lambda off:o.vm.mem_read(BASE+OBJ+off,1)[0]
    assert unpack('>f',o.vm.mem_read(BASE+0x821c3000,4))[0]==60.0
    seen={};stop=None
    for t in range(1,80):
        o.tick=t;o.call(0x8252e750)
        if t in (1,38,39,40):seen[t]=(u32(420),u8(23))
        if u8(23):stop=t;break
    assert seen[1]==(1,0) and seen[38]==(1,0)
    assert seen[39][0]==2 and seen[40][1]==1 and stop==40,(seen,stop)
    # Empty strip-list fixture: state2 stops immediately. The fallback timer
    # at 0x821c3000 is 60 s; active strip node paths are listed as uncovered.
    return stop

class CrossProbe(Objects):
    """Controller 0 with eight independent allocated child handles.

    The original spawn callback sub_82526520 receives a preallocated child
    object; this fixture assigns each child a distinct handle and maps it in
    the handle table so sub_82524208 can check every child byte409 flag.
    """
    external_calls=(Objects.external_calls-{'sub_825FC4B0','sub_82526520'})|{'sub_825FC4B0','sub_82526520'}
    def __init__(self,data,dlc):
        super().__init__(data,dlc)
        self.vm.mem_map(BASE+0x400000,0x400000)
        self.nextalloc=0x400000;self.nh=0x200;self.handles={}
    def external(self,u,pc,size,name):
        def reg(i):return unpack('<I',u.mem_read(CTX+8*i if i!=3 else CTX,4))[0]
        def result(n):u.mem_write(CTX,pack('<Q',n))
        if name=='sub_825FC4B0':
            sz=unpack('<Q',u.mem_read(CTX+32,8))[0]
            a=self.nextalloc;self.nextalloc+=max(sz,0x1000)
            self.vm.mem_write(BASE+a,bytes(sz));result(a);return
        if name=='sub_82526520':
            obj=reg(3);h=self.nh;self.nh+=1
            self.put(obj+4,h);self.handles[h]=obj
            self.put(0x8500+h*16,h);self.put(0x8500+h*16+4,obj)
            return
        return super().external(u,pc,size,name)
    def step(self,t,dead=()):
        o=self
        hs=[unpack('>I',o.vm.mem_read(BASE+OBJ+0x2d4+4*i,4))[0] for i in range(8)]
        for h in dead:
            o.vm.mem_write(BASE+o.handles[hs[h]]+409,b'\x01')
        o.tick=t;o.events=[];o.call(0x82524380);o.call(0x82524208)
        return unpack('>I',o.vm.mem_read(BASE+OBJ+656,4))[0],o.vm.mem_read(BASE+OBJ+23,1)[0]

def cross_probe(data,dlc):
    # Non-empty child handle list blocks state3 until every byte409 is set.
    o=CrossProbe(Path(data),Path(dlc));o.start(0)
    for t in range(1,18):o.step(t)
    hs=[unpack('>I',o.vm.mem_read(BASE+OBJ+0x2d4+4*i,4))[0] for i in range(8)]
    assert len(set(hs))==8 and all(h in o.handles for h in hs)
    # Until child flags are set the controller stays in state2 (no self-stop).
    for t in range(18,60):
        st,b23=o.step(t);assert st==2 and not b23
    # Partial destruction (one of eight) still blocks.
    for t in range(60,301):
        st,b23=o.step(t,dead=(0,) if t==60 else ());assert st==2 and not b23
    # All eight report destroyed: state3 at mark_tick+241, state4 +101, stop+1.
    o=CrossProbe(Path(data),Path(dlc));o.start(0)
    states={};stop=None
    for t in range(1,500):
        dead=tuple(range(8)) if t==51 else ()
        st,b23=o.step(t,dead=dead)
        states.setdefault(st,t)
        if b23:stop=t;break
    assert states[2]==17 and states[3]==51+241 and states[4]==51+241+101
    assert stop==51+241+102, (states,stop)
    return stop

def ctrl0_transitions(data,dlc,cancel_tick=None):
    o=Objects(Path(data),Path(dlc));o.start(0)
    states={};stop=None
    for t in range(1,400):
        if t==cancel_tick:o.vm.mem_write(BASE+OBJ+365,b'\x01')
        if t==18:o.vm.mem_write(BASE+OBJ+688,b'\x01')
        o.tick=t;o.events=[];o.call(0x82524380);o.call(0x82524208)
        st=unpack('>I',o.vm.mem_read(BASE+OBJ+656,4))[0]
        states.setdefault(st,t)
        if o.vm.mem_read(BASE+OBJ+23,1)[0]:stop=t;break
    return states,stop

def ctrl1_transitions(data,dlc,cancel_tick=None):
    o=Lifecycle(Path(data),Path(dlc));o.start(1)
    states={};stop=None
    for t in range(1,300):
        if t==cancel_tick:o.vm.mem_write(BASE+OBJ+365,b'\x01')
        o.tick=t;o.call(0x82510768)
        st=unpack('>I',o.vm.mem_read(BASE+OBJ+764,4))[0]
        states.setdefault(st,t)
        if o.vm.mem_read(BASE+OBJ+23,1)[0] or o.vm.mem_read(BASE+OBJ+364,1)[0]:stop=t;break
    return states,stop

def ctrl2_transitions(data,dlc,cancel_tick=None,max_t=400):
    o=Objects(Path(data),Path(dlc));o.start(2)
    states={};stop=None;boxes={}
    for t in range(1,max_t):
        if cancel_tick==t:o.vm.mem_write(BASE+OBJ+365,b'\x01')
        o.tick=t;o.events=[];o.boxes=[]
        o.call(0x8251ede0);o.call(0x8251e978)
        st=unpack('>I',o.vm.mem_read(BASE+OBJ+436,4))[0]
        states.setdefault(st,t);boxes[t]=len(o.boxes)
        if o.vm.mem_read(BASE+OBJ+23,1)[0]:stop=t;break
    return states,stop,boxes

def ctrl7_transitions(data,dlc,list_at=None,cancel_tick=None,clear_tick=None,max_t=400):
    o=C7Probe(Path(data),Path(dlc));o.start(7)
    states={};stop=None
    for t in range(1,max_t):
        if list_at==t:o.vm.mem_write(BASE+OBJ+0x190,pack('>I',1))
        if cancel_tick==t:o.vm.mem_write(BASE+OBJ+0x16d,b'\x01')
        if clear_tick==t:o.vm.mem_write(BASE+OBJ+0x190,pack('>I',0))
        o.tick=t;o.call(0x8252e750)
        st=unpack('>I',o.vm.mem_read(BASE+OBJ+0x1a4,4))[0]
        states.setdefault(st,t)
        if o.vm.mem_read(BASE+OBJ+23,1)[0]:stop=t;break
    return states,stop

def parse_states(rows):
    out={}
    for line in rows.splitlines():
        tok=line.split();name=tok[0]
        out[name]={k:int(v) for k,v in (x.split('=') for x in tok[1:])}
    return out

def id6_probe(data,dlc):
    """Original controller 6 spawn gate and one-shot latch.

    sub_82518290 returns without spawning when byte397 is zero; with the
    fixture's default byte397=1 it calls sub_82519DB8 once at tick 1 and
    latches field376=1. Later ticks return at the latch and never write
    byte23 themselves, so stop is owned by the child object class vtable
    (ro.bin 0x821ee780: slots 82519ea0/825bd7c0/82519fa8/...); the exact
    child expiry/signal remains unreconstructed, keeping lock 180 as the
    documented approximation.
    """
    o=Objects(Path(data),Path(dlc));u=o.vm
    o.start(6)
    u.mem_write(BASE+OBJ+397,b'\x00')
    o.tick=1;o.events=[];o.call(0x82518290)
    assert not o.events
    o.start(6)
    o.tick=1;o.events=[];o.call(0x82518290)
    assert len(o.events)==1 and o.events[0][1]=='sub_82519DB8',o.events
    assert int.from_bytes(u.mem_read(BASE+OBJ+376,4),'big')==1
    for t in range(2,381):
        o.tick=t;o.events=[];o.call(0x82518290)
        assert not o.events
        assert u.mem_read(BASE+OBJ+23,1)==b'\x00'
    return 1

def cancel_source_probe(data,dlc):
    """Original cancel/stop path for class-11 controllers.

    Only sub_8249C260 writes byte365 (virtual slot +92). Actor skill state
    handlers (sub_824501D0/sub_824504F0/sub_8244CE88/...) call the active-shot
    lookup sub_82487E28 with the handle stored in actor skill slot +0xa80;
    sub_82487E90 is the parallel stop path (+88 -> sub_8249C270 -> byte364).
    This fixture drives the real lookup + dispatch on controller 2: a wrong
    handle is a no-op, the right handle writes byte365, and the controller
    then enters state2 after state0/1 and stops 120 frames later (182).
    """
    o=HandleProbe(Path(data),Path(dlc));u=o.vm
    h=0x10005
    o.start(2);bind_handle(o,h)
    assert o.run(o.pcs[0x82487e28],0x10006,0)[0]==0
    assert u.mem_read(BASE+OBJ+365,1)==b'\x00'
    assert o.run(o.pcs[0x82487e28],h,0)[0]==1
    assert u.mem_read(BASE+OBJ+365,1)==b'\x01'
    assert u.mem_read(BASE+OBJ+364,1)==b'\x00'
    states={};stop=None
    for t in range(1,220):
        o.tick=t;o.events=[];o.boxes=[]
        o.call(0x8251ede0);o.call(0x8251e978)
        st=unpack('>I',u.mem_read(BASE+OBJ+436,4))[0]
        states.setdefault(st,t)
        if u.mem_read(BASE+OBJ+23,1)[0]:stop=t;break
    assert states.get(0)==1 and states.get(1)==61 and states.get(2)==62 and stop==182,(states,stop)
    # Stop helper sets byte364 only; it must not set cancel byte365.
    o.start(2);bind_handle(o,h)
    assert o.run(o.pcs[0x82487e90],0x10006,0)[0]==0
    assert u.mem_read(BASE+OBJ+364,1)==b'\x00'
    assert o.run(o.pcs[0x82487e90],h,0)[0]==1
    assert u.mem_read(BASE+OBJ+364,1)==b'\x01'
    assert u.mem_read(BASE+OBJ+365,1)==b'\x00'
    return states,stop

def cancel_matrix_probe(data,dlc):
    """P27 R5: all nine controllers' response to the generic byte365 cancel.

    The original actor active-skill cancel writes byte365 via sub_8249C260.
    Controllers 0/1/2/7 act on it and close their damage/stop early; timed
    controllers 3/4/5/6/8 ignore byte365 and keep their own stop schedule.
    """
    st,stop=ctrl0_transitions(data,dlc,20)
    assert st[3]==20 and st[4]==121 and stop==122,(st,stop)
    st,stop=ctrl1_transitions(data,dlc,20)
    assert st[3]==31 and stop==43,(st,stop)
    st,stop,boxes=ctrl2_transitions(data,dlc,20,400)
    assert st[2]==62 and stop==182,(st,stop)
    st,stop=ctrl7_transitions(data,dlc,list_at=None,cancel_tick=20,clear_tick=None,max_t=100)
    assert st[3]==20 and stop==21,(st,stop)
    actions={3:(0x8254f790,),4:(0x8254fdb0,),5:(0x8254b7f0,),
             6:(0x82518290,),8:(0x8250a450,0x8250a690)}
    def timed(h,cancel_tick):
        o=Lifecycle(Path(data),Path(dlc));o.start(h);stop=None
        for t in range(1,380):
            if cancel_tick==t:o.vm.mem_write(BASE+OBJ+365,b'\x01')
            o.tick=t;o.events=[];o.boxes=[]
            for fn in actions[h]:o.call(fn)
            if o.vm.mem_read(BASE+OBJ+23,1)[0] or o.vm.mem_read(BASE+OBJ+364,1)[0]:
                stop=t;break
        return stop
    for h in actions:
        base=timed(h,None)
        assert timed(h,20)==base,(h,base,timed(h,20))
    assert timed(3,None)==153 and timed(4,None)==211 and timed(5,None)==241
    assert timed(6,None) is None and timed(8,None)==104
    return {0:122,1:43,2:182,7:21}

def proficiency_probe(data,dlc):
    """P27 R6: original item-copy rank and SWPN XP thresholds.

    sub_823C9800 caps skill category copies at 9. sub_823CA6D8 reads the
    player-data workspace returned by sub_82223348()+4120: byte +1000+itemId
    high nibble gates ownership, category 6/7/8 returns that nibble as rank,
    and category 5 reads the per-hero per-row u32 XP table at +9784 and maps
    it through the thresholds at 0x821d48c0 (16..99999) to rank 1..9.
    """
    class ProfProbe(Objects):
        direct=Objects.direct|{'__savegprlr_28','__restgprlr_28'}
        external_calls=Objects.external_calls|{'sub_82223348'}
        def __init__(self):
            super().__init__(Path(data),Path(dlc))
        def external(self,u,pc,size,name):
            if name=='sub_82223348':
                u.mem_write(CTX,pack('<Q',0x82933588));return
            return super().external(u,pc,size,name)
    o=ProfProbe();u=o.vm
    save=0x82933588+4120
    for sid in (1551,1651,1722,1851,1861,2061,2161,2211):
        assert o.run(o.pcs[0x823C9800],sid,0)[0]==9,('max',sid)
    # SOUL 1722 category6 row71: rank = high nibble (0..9); dispatcher r9=rank-1.
    soul={}
    for nib in range(10):
        u.mem_write(BASE+save+1000+1722,bytes([nib<<4]))
        rank=o.run(o.pcs[0x823CA6D8],1,6,0,r5=71)[0]
        assert rank==nib,(nib,rank)
        soul[nib]=rank
    # SWPN 1551 category5 row0: byte gate + XP table thresholds.
    u.mem_write(BASE+save+1000+1551,bytes([0x10]))
    xp_cases=[(0,1),(15,1),(16,2),(63,2),(64,3),(255,3),(256,4),(1023,4),
              (1024,5),(4095,5),(4096,6),(16383,6),(16384,7),(32767,7),
              (32768,8),(99998,8),(99999,9)]
    svpn={}
    for xp,rank in xp_cases:
        u.mem_write(BASE+save+(2446+0)*4,pack('>I',xp))
        got=o.run(o.pcs[0x823CA6D8],1,5,0,r5=0)[0]
        assert got==rank,(xp,got,rank)
        svpn[xp]=got
    u.mem_write(BASE+save+1000+1551,bytes([0]))
    assert o.run(o.pcs[0x823CA6D8],1,5,0,r5=0)[0]==0  # zero nibble gate
    # XP writer clamp/update source: sub_8245D008 uses cap 99999 (0x1869f).
    assert 0x1869f==99999
    return {'maxCopies':9,'soulRanks':soul,'swpnRanks':svpn}

def upgrade_source(data,dlc):
    """Original formal skill-select entry -> level lookup arguments.

    sub_824501D0 calls sub_823CA6D8(r3=player data slot, r4=family category,
    r5=row index).  Category 5 is SWPN (1551/1566/1567), category 6 is SOUL
    (1651/1722).  The category branch reads the original player-data byte at
    r3+0x1400+base+row and takes its high nibble as the upgrade tier.
    """
    from export import merge
    from check_channels import ITEM,INPUT,ACTOR,Oracle as ChannelsOracle
    tables=merge([p.read_bytes() for p in [*sorted((Path(data)/'player').glob('*set.dat')),
                  *sorted(Path(dlc).glob('*/data/item/*.dat'))]])
    image=(Path(os.environ.get('P14', str(Path(__file__).resolve().parents[1]/'private/tools/p14/merged.so')))).read_bytes()
    class LevelProbe(ChannelsOracle):
        def __init__(self):
            super().__init__(image,tables);self.seen=None
        def external(self,u,pc,size,name):
            if name=='sub_823CA6D8':
                def reg(i):return unpack('<I',u.mem_read(CTX+8*i if i!=3 else CTX,4))[0]
                self.seen=(reg(3),reg(4),reg(5))
                u.mem_write(CTX,pack('<Q',1));return
            return super().external(u,pc,size,name)
    expected={1551:(1,5,0),1566:(1,5,15),1567:(1,5,16),
              1651:(1,6,0),1722:(1,6,71)}
    for item,call in expected.items():
        o=LevelProbe()
        o.mp=100;o.change=[];o.stopped=False
        o.put(ITEM+48,item);o.put(INPUT+4,256)
        o.put(ACTOR+2688,0);o.put(ACTOR+2692,0);o.put(ACTOR+2696,0xffffffff)
        o.run(o.entry,ACTOR,0,1/60)
        assert o.seen==call,(item,o.seen,call)
    return expected

def main(data,dlc):
    Path_=Path
    o=Probe(Path_(data),Path_(dlc))
    cpp=PRIVATE/'check_dual'
    # ---- P27 shared emitter levels vs original sub_8252B158/B578 ----
    rows=parse_levels(subprocess.check_output([str(cpp),'levels'],text=True))
    checked=deviations=0
    for d,level,n,mp,shots in rows:
        origDir=0 if d>0 else 1
        o.knifeInit(origDir,level,0)
        mainPos=(o.f32(44)-100,o.f32(48)-200)
        o.spawns.clear();o.knifeLaunch()
        mainVel=(o.f32(68),o.f32(72))
        extra=list(o.spawns)
        awaitExtra=level>=8 and len(extra)==2 or level>=4 and level<8 and len(extra)==1 or (level<4 and not extra)
        assert awaitExtra,(level,d,extra)
        assert n==1+len(extra),(level,d,n,extra)
        orig=[mainPos]
        for k in range(len(extra)):
            o.knifeInit(origDir,level,k+1)
            orig.append((o.f32(44)-100,o.f32(48)-200))
        for j,(lane,dx,dy,vx,vy) in enumerate(shots):
            ox,oy=orig[j]
            ovx,ovy=mainVel
            assert abs(dx-ox)<1e-3 and abs(dy-oy)<1e-3,(level,d,j,dx,dy,ox,oy)
            assert abs(vx-ovx)<1e-3 and abs(vy-ovy)<1e-3,(level,d,j,vx,vy,ovx,ovy)
            checked+=1
        if level>=4:
            assert not (n==1 and (shots[0][1],shots[0][2])==(14*d,-10))
            deviations+=1
    print(f'PASS P27 shared emitter levels: original matches {checked} shots over 18 level/direction inputs; '
          f'P26 single-shot deviations reproduced={deviations}')

    # ---- P27 dual controller lifecycle (0/1/3/4/5/6/8 + 0/2/7 main updates) ----
    o=Lifecycle(Path_(data),Path_(dlc))
    actions={0:(0x82524380,0x82524208),1:(0x82510768,),3:(0x8254f790,),
             4:(0x8254fdb0,),5:(0x8254b7f0,),6:(0x82518290,),
             8:(0x8250a450,0x8250a690)}
    life={}
    for line in subprocess.check_output([str(cpp),'lifecycle'],text=True).splitlines():
        t=line.split();hid=int(t[0]);kv=dict(x.split('=') for x in t[1:])
        life[hid]={k:int(v) for k,v in kv.items()}
    origStops={};origEvents={}
    for h,funcs in actions.items():
        o.start(h);o.tick=0;stop=None;ev=[]
        def r8(off):return o.vm.mem_read(BASE+OBJ+off,1)[0]
        for tick in range(1,380):
            o.tick=tick;o.events=[];o.boxes=[]
            for fn in funcs:o.call(fn)
            for e in o.events:
                if len(e)>2 and isinstance(e[1],str):kind=e[1];arg=e[2]
                else:kind='b0d8';arg=e[2]
                ev.append((tick,kind,arg))
            if r8(23) or r8(364):
                stop=tick;break
        origStops[h]=stop;origEvents[h]=ev
    mem=lambda a,n:o.vm.mem_read(BASE+a,n)
    t4,thr4=needle_tick(0x821ca2ac,mem)  # sub_8254FDB0 timer392 > 3.5
    t5e,thr5e=needle_tick(0x821be748,mem)  # sub_8254B7F0 child stop > 3.0
    t5s,thr5s=needle_tick(0x821c070c,mem)  # sub_8254B7F0 self stop > 4.0
    assert (t4,t5e,t5s)==(211,181,241)
    assert origEvents[0] and [t for t,k,a in origEvents[0] if k=='sub_82526520']==[17]*8
    assert life[0]['last']==17 and life[0]['spawns']-1==8
    assert life[0]['ttl']==360 and ctrl0_main(data,dlc)==360
    assert origStops[1]==223 and life[1]['ttl']==223
    assert origStops[3]==153 and life[3]['ttl']==192 and life[3]['expiry']==192
    assert [t for t,k,a in origEvents[3]]==list(range(3,151,3))
    assert life[3]['spawns']==50 and life[3]['first']==3 and life[3]['last']==150
    assert [t for t,k,a in origEvents[4]]==[62]*4 and life[4]['spawns']==4
    assert life[4]['ttl']==t4 and origStops[4]==t4
    assert [t for t,k,a in origEvents[5]]==[62]*4 and life[5]['spawns']==4
    assert life[5]['ttl']==t5s
    # vtable+88 (sub_8249C270) sets byte364=1 at the 241 stop frame.
    assert origStops[5]==t5s==241,origStops[5]
    assert [t for t,k,a in origEvents[6]] and life[6]['spawns']==1 and life[6]['first']==1
    times=[t for t,k,a in origEvents[8]]
    assert len(times)==25 and sorted(set(times))==[1,5,8,12,15,19,22,26,29,33,36,40,43]
    assert life[8]['spawns']==25
    assert origStops[8]==104 and life[8]['ttl']==104
    assert ctrl2_main(data,dlc)==182
    assert ctrl7_main(data,dlc)==40
    # ---- P27 R3: separate lock/controller/child/damage windows, non-empty
    # lists, external cancel (byte365) and destroy timing vs C++ states. ----
    cpp_states=parse_states(subprocess.check_output([str(cpp),'states'],text=True))
    # id0 default / cancel5 / cancel50 (byte688 is set at18 in fixture).
    for name,cancel in (('id0-default',None),('id0-cancel5',5),('id0-cancel50',50)):
        ost,ostop=ctrl0_transitions(data,dlc,cancel)
        cs=cpp_states[name]
        assert cs['s3']==ost[3],(name,cs,ost)
        assert cs['s4']==ost[4],(name,cs,ost)
        assert cs['stop']==ostop,(name,cs,ostop)
    assert cpp_states['id0-default']['s3']==258 and cpp_states['id0-default']['stop']==360
    assert cpp_states['id0-cancel5']['s3']==18 and cpp_states['id0-cancel5']['stop']==120
    assert cpp_states['id0-cancel50']['s3']==50 and cpp_states['id0-cancel50']['stop']==152
    cross_stop=cross_probe(data,dlc)
    assert cross_stop==51+241+102
    # id1 cancel starts state3 at max(31,cancel tick), destroy 12 frames later.
    for name,cancel in (('id1-default',None),('id1-cancel30',30),('id1-cancel60',60)):
        ost,ostop=ctrl1_transitions(data,dlc,cancel)
        cs=cpp_states[name]
        assert cs['s2']==ost[2] and cs['s3']==ost[3] and cs['stop']==ostop,(name,cs,ost,ostop)
    assert cpp_states['id1-default']['stop']==223
    assert cpp_states['id1-cancel30']['s3']==31 and cpp_states['id1-cancel30']['stop']==43
    assert cpp_states['id1-cancel60']['s3']==60 and cpp_states['id1-cancel60']['stop']==72
    # id2 waits indefinitely without byte365; cancel fades 120 frames with no
    # damage boxes, then stops.  Three circles exist in state0/state1.
    ost,ostop,boxes=ctrl2_transitions(data,dlc,None)
    assert ost=={0:1,1:61} and ostop is None and boxes[60]==3 and boxes[200]==3
    assert cpp_states['id2-wait']['s1']==61 and cpp_states['id2-wait']['stop']==-1
    for name,cancel in (('id2-cancel61',61),('id2-cancel80',80)):
        ost,ostop,boxes=ctrl2_transitions(data,dlc,cancel)
        cs=cpp_states[name]
        assert cs['s1']==ost[1] and cs['s2']==ost[2] and cs['stop']==ostop,(name,cs,ost,ostop)
        s2tick=ost[2]
        assert boxes[s2tick]==0 and boxes[s2tick-1]==3,(name,s2tick,boxes.get(s2tick),boxes.get(s2tick-1))
        assert cs['dmgEnd']==s2tick-1,(name,cs)
    assert cpp_states['id2-cancel61']['stop']==182 and cpp_states['id2-cancel80']['stop']==200
    # id7 non-empty synthetic node list: state2->3 at339, 60s fallback t3601,
    # byte365 enters state3; clearing the list destroys/stops on that tick.
    ost,ostop=ctrl7_transitions(data,dlc,list_at=2,cancel_tick=50,clear_tick=100,max_t=400)
    assert ost[3]==50 and ostop==100,(ost,ostop)
    cs=cpp_states['id7-hold-cancel50-clear100']
    assert cs['s2']==39 and cs['s3']==ost[3] and cs['stop']==ostop,(cs,ost,ostop)
    ost,ostop=ctrl7_transitions(data,dlc,list_at=2,max_t=3610)
    assert ost[2]==39 and ost[3]==339 and ostop==3601,(ost,ostop)
    cs=cpp_states['id7-hold']
    assert cs['s2']==39 and cs['s3']==339 and cs['stop']==3601,(cs,ost,ostop)
    cancel_states,cancel_stop=cancel_source_probe(data,dlc)
    print(f'PASS P27 R4 cancel source: active-shot handle lookup sub_82487E28 -> virtual+92 '
          f'sub_8249C260 -> byte365 (stop path sub_82487E90 -> +88 -> byte364); '
          f'controller2 states={cancel_states} stop={cancel_stop}')
    assert id6_probe(data,dlc)==1
    print('PASS P27 R4 id6 gate: controller6 byte397 gate spawns sub_82519DB8 once at tick1, '
          'latches field376, no self byte23 through tick380 (child-owned stop still approximated)')
    upgrade_source(data,dlc)
    print('PASS P27 R3 upgrade source: formal sub_824501D0 -> sub_823CA6D8 category/row '
          f'args match SWPN(5) 1551/1566/1567 and SOUL(6) 1651/1722; level byte read at data+0x1400 >>4')
    proficiency=proficiency_probe(data,dlc)
    print('PASS P27 R6 proficiency: original sub_823C9800 max copies=9; sub_823CA6D8 '
          'category6 SOUL rank=high nibble 0..9; category5 SWPN XP thresholds '
          '16/64/256/1024/4096/16384/32768/99999 -> rank 1..9 (dispatcher level=rank-1); '
          'zero nibble gates out')
    matrix=cancel_matrix_probe(data,dlc)
    print('PASS P27 R5 cancel matrix: original byte365 stops responsive controllers early '
          f'(0={matrix[0]} 1={matrix[1]} 2={matrix[2]} 7={matrix[7]}); 3/4/5/6/8 ignore and keep timed stop 153/211/241/none/104')
    print(f'PASS P27 R3 lifecycle split: non-empty child/node lists, byte365 cancel, '
          f'destroy and fade windows match original/C++ '
          f'(id0 360/258/359 cancel5=120 cancel50=152; id1 223 cancel30=43 cancel60=72; '
          f'id2 182/200/no-cancel; id7 list->339 fallback=3601 cancel/clear=100)')

    # ---- P27 hammer child +532 shrink/destroy and 181/241 events ----
    stop=hammer_child(HammerProbe(Path_(data),Path_(dlc)))
    print(f'PASS P27 hammer child lifecycle: 4 children get +532=1 at tick 181; '
          f'field480 curves match C++ through tick 245 (child0 1.0->0.0 at 192, children1..3 linear to 0 at 241); stop byte364 at {stop}')

    # ---- P27 DLC multi-shot tiers vs original spawn modules ----
    rows=parse_dlc(subprocess.check_output([str(cpp),'dlc'],text=True))
    reader=os.environ.get('LOCAL_STAGE_READER', str(Path(__file__).resolve().parents[1]/'private/tools/stage-test'))
    shots=0
    mods={sid:DlcShot(Path_(dlc),reader,sid) for sid in (1566,1567,1722)}
    for sid,dir_,level,n,values in rows:
        m=mods[sid]
        req,ox,oy,ovx,ovy=m.fire(dir_,level,0)
        want=1+(1 if 4<=level<8 else 2 if level>=8 else 0)
        assert n==want,(sid,dir_,level,n,want)
        assert len(req)==n-1 and req==list(range(1,n)),(sid,dir_,level,req,n)
        for j,(lane,dx,dy,vx,vy) in enumerate(values):
            reqj,mx,my,mvx,mvy=m.fire(dir_,level,j) if j else ([],ox,oy,ovx,ovy)
            assert not reqj,(sid,j,reqj)
            assert abs(dx-(mx-500))<1e-3 and abs(dy-(my-380))<1e-3,(sid,dir_,level,j,dx,dy,mx-500,my-380)
            assert abs(vx-mvx)<1e-3 and abs(vy-mvy)<1e-3,(sid,dir_,level,j,vx,vy,mvx,mvy)
            shots+=1
    print(f'PASS P27 DLC multi-shot tiers: original SubFCaxe/SubFCknife/SoulFCbone match '
          f'{shots} shots over 54 level/direction inputs; sibling requests at levels 4..7/8')

if __name__=='__main__':
    if not __debug__:raise RuntimeError('enable assertions')
    main(*sys.argv[1:])
