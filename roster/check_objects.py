"""P26 host test for the supplied P14 shot controllers.

Two title-update windows supply guest constants. These inputs stay private.
The allocator, environment, renderer, audio and object handles are fixtures.
Only calls captured at shot constructors and collision registration are tested.
"""
from pathlib import Path
from io import BytesIO
from hashlib import sha256
from struct import iter_unpack,pack,unpack,calcsize
import math,os,sys,subprocess
from elftools.elf.elffile import ELFFile
from unicorn.arm64_const import UC_ARM64_REG_X0
from check_channels import Oracle,BASE,CTX,CB
from export import merge

OBJ=0x10000
CTOR=(0x82523F48,0x8250FA28,0x8251DDB8,0x8254F5E0,0x8254F9C0,0x8254B470,0x82518020,0x8252E370,0x82509F30)
PRIVATE=Path(__file__).parent/'private'

class Objects(Oracle):
    direct=Oracle.direct|{'sub_824D3CB8'}|{
        f'__{action}{bank}_{n}' for action in ('save','rest')
        for bank in ('fpr','gprlr') for n in range(12,32)}
    slots=tuple(range(4,512,4))
    external_calls=Oracle.external_calls|{'sub_'+s.upper() for s in """
        82223298 822232d8 82225a58 82225b40 82239218 82250ad8 82268290 823c3150
        823c4c40 82483918 824844b8 824b96f8 824f6238 8250a8f0 82510e78 82511220
        825115d0 82519db8 8251f2f8 8251f458 8251f5d8 82523e48 82525018 82525d88
        82526520 8252b0d8 8252f000 82534a18 8254c578 82550558 82568508 82591ab8
        82591bf0 82599310 825c0558 825c07c8 825c0958 825c09a8 825fc4b0 825fc588
        82755380 82755460 82596790 8245cd58
        """.split()}
    def __init__(self,data,dlc):
        tables=merge([p.read_bytes() for p in [*sorted((data/'player').glob('*set.dat')),
                      *sorted(dlc.glob('*/data/item/*.dat'))]])
        image=Path(os.environ.get('P14', str(Path(__file__).resolve().parents[1]/'private/tools/p14/merged.so'))).read_bytes()
        super().__init__(image,tables)
        elf=ELFFile(BytesIO(image))
        syms=elf.get_section_by_name('.dynsym')
        self.pcs={int(s.name[4:],16):s['st_value'] for s in syms.iter_symbols()
                  if s.name.startswith('sub_') and len(s.name)==12}
        u=self.vm
        for target,info,_ in iter_unpack('<QQq',elf.get_section_by_name('.rela.dyn').data()):
            if info&0xffffffff!=1025:continue
            symbol=syms.get_symbol(info>>32)
            if 'VectorMaskL' in symbol.name:u.mem_write(target,pack('<Q',symbol['st_value']))
        for a,size in ((0x82102000,0x5000),(0x821c6000,0x1000),(0x821d4000,0x1000),
                       (0x821de000,0x1000),(0x8291d000,0x1000)):
            u.mem_unmap(BASE+a,size)
        for addr,file,digest in (
            (0x82100000,'ro.bin','219d36cef4d2d55c8adcec7f6ea85649582d12cb708f08c383f031b27f6bdd0c'),
            (0x828e0000,'data26.bin','de3f23f24c9bbdc653c152c1ed1520f0b304aee6a11e27c9ccc7873d36c16688')):
            b=(PRIVATE/file).read_bytes()
            assert sha256(b).hexdigest()==digest
            u.mem_map(BASE+addr,len(b))
            u.mem_write(BASE+addr,b)
        assert sha256(u.mem_read(BASE+0x821c9fb8,324)).hexdigest()=='362d713f51d63a1ef92431b31839be3387facd1b8b8986487bb7f8acd300d2df'
        u.mem_map(BASE+0x82930000,0x100000)
        u.mem_map(BASE+0x820f0000,0x10000)
        self.put(0x82920000-9960,0x8200)
        self.put(0x82920000-9744,0x8200)
        self.put(0x8200+172,0x8500)
        for a in [0x8200,0x8300,0x8400,0x8500]:self.put(a,0x4000)
    def read(self,k,fmt='>I'):
        return unpack(fmt,self.vm.mem_read(BASE+k,calcsize(fmt)))
    def external(self,u,pc,size,name):
        def reg(i):return unpack('<I',u.mem_read(CTX+8*i if i!=3 else CTX,4))[0]
        def result(n):u.mem_write(CTX,pack('<Q',n))
        def scalar(n):return unpack('<d',u.mem_read(CTX+0x150+8*n,8))[0]
        if name=='_ZN3rex7runtime23ResolveIndirectFunctionEj':
            slot=u.reg_read(UC_ARM64_REG_X0)
            if slot in self.pcs:slot=4
            assert slot in self.slots,hex(slot)
            u.reg_write(UC_ARM64_REG_X0,CB+slot)
        elif name in ('sub_82755460','sub_82755380'):
            trig=math.cos if name.endswith('5460') else math.sin
            u.mem_write(CTX+0x158,pack('<d',trig(scalar(1))))
        elif name=='sub_825FC4B0':result(0x12000)
        elif name=='sub_825C0958':u.mem_write(CTX+0x158,pack('<d',(scalar(1)+scalar(2))*.5))
        elif name=='sub_8252B0D8':
            self.events.append((self.tick,*self.read(reg(4),'>ff'),reg(5)))
            result(1)
        elif name=='sub_823C4C40':
            self.boxes.append(self.read(reg(3)+8,'>8f'))
        elif name in ('sub_82550558','sub_8254C578','sub_82519DB8','sub_8250A8F0','sub_82526520'):
            self.events.append((self.tick,name,scalar(1)))
            self.put(reg(3)+4,7)
        elif name=='sub_82483918':result(1)
        else:result(0)
    def start(self,h=None):
        self.vm.mem_write(BASE+0x6000,pack('>ff',100,200))
        self.vm.mem_write(BASE+OBJ,bytes(4096))
        self.put(OBJ,0x4000)
        self.vm.mem_write(BASE+OBJ+44,pack('>ff',100,200))
        self.put(OBJ+164,1)
        self.put(OBJ+216,0x8300)
        for k in (0,4,8):self.put(0x8300+k,0x8400)
        self.vm.mem_write(BASE+OBJ+272,pack('>ff',100,.2))
        self.events=[];self.boxes=[];self.tick=0
        if h is not None:self.call(CTOR[h],h)
    def call(self,func,h=None):
        def setup(u):
            for i,n in ((6,1),(7,0),(8,32),(9,0),(10,0)):
                u.mem_write(CTX+8*i,pack('<Q',n))
            if h in (0,1,7):u.mem_write(CTX+40,pack('>ff',100,200)[::-1])
        self.run(self.pcs[func],OBJ,0x2000,1/60,r5=0x6000,registers=setup if h is not None else None)
    def field(self,offset,value):
        self.vm.mem_write(BASE+OBJ+offset,pack('>f',value))

def main(data,dlc):
    o=Objects(Path(data),Path(dlc))
    records=subprocess.check_output([PRIVATE/'check_dual','objects']).splitlines()
    rows={i:[] for i in range(10)}
    for row in records:
        h,*values=map(float,row.split())
        rows[h].append(values)
    actions={0:(0x82524380,0x82524208),3:(0x8254f790,),4:(0x8254fdb0,),
             5:(0x8254b7f0,),6:(0x82518290,),8:(0x8250a450,0x8250a690)}
    count=0
    for h,functions in actions.items():
        o.start(h)
        for j in range(1,161):
            o.tick=j
            for fn in functions:o.call(fn)
        shots=[r for r in rows[h] if r[3]==0 and (h or r[1]==1)]
        native=[r[0] for r in shots]
        source=[r[0] for r in o.events]
        assert source==native,(h,source,native)
        count+=len(native)
        if h in (4,8):
            for event,shot in zip(o.events,shots):
                theta=event[2];speed=4 if h==8 else 1
                if abs(shot[-2]-speed*math.cos(theta))>1e-4 or abs(shot[-1]-speed*math.sin(theta))>1e-4:
                    raise AssertionError((event,shot))
    assert count==92
    for left,r in zip((1,0),rows[9]):
        o.start()
        def knife(u):
            for i,n in ((6,left),(7,0),(8,0),(9,0)):u.mem_write(CTX+8*i,pack('<Q',n))
        o.run(o.pcs[0x8252b158],OBJ,0x2000,1/60,r5=0x6000,registers=knife)
        o.call(0x8252b578)
        assert tuple(r[4:6])==o.read(OBJ+44,'>ff')
        assert tuple(v*60 for v in r[-2:])==o.read(OBJ+68,'>ff')
        assert not o.events
    assert len(rows[9])==2
    o.start(1)
    for j in range(1,31):
        o.call(0x82510768)
        assert o.read(OBJ+764)==(1+(j>=30),)
    stroke=next(r for r in rows[1] if r[3]==30)
    assert abs(stroke[5]-180-o.read(OBJ+592,'>f')[0])<.001
    o.start(2)
    circles=0
    for n in range(180):
        o.call(0x8251ede0)
        o.boxes=[]
        o.call(0x8251e978)
        native=[r[4:8] for r in rows[2] if r[3]==n]
        assert len(o.boxes)==len(native)==3
        for box,r in zip(o.boxes,native):
            assert all(abs(a-b)<.001 for a,b in zip(box,r)),(n,box,r)
            circles+=1
    o.start()
    o.vm.mem_write(BASE+OBJ+380,b'\x01')
    o.call(0x8252b578)
    assert all(tuple(v*60 for v in r[-2:])==o.read(OBJ+68,'>ff') for r in rows[3])
    o.start()
    def setup(u):u.mem_write(CTX+32,pack('>ff',100,200)[::-1])
    o.run(o.pcs[0x8252f6f8],OBJ,0x6000,1/60,registers=setup)
    def halfbox():
        a,b,c,d=o.boxes[0][:4]
        return [(c-a)/2,(d-b)/2]
    assert all(r[6:8]==halfbox() for r in rows[7])
    o.start();o.field(396,.3);o.call(0x82526e30)
    assert all(r[6:8]==halfbox() for r in rows[0] if r[1]==1)
    o.start();o.field(392,180);o.field(396,200);o.call(0x82550948)
    assert rows[4][0][7]==halfbox()[1]
    o.start();o.field(392,160);o.field(396,200);o.field(480,.3)
    o.vm.mem_write(BASE+OBJ+444,b'\x01')
    o.call(0x8254cb40)
    assert halfbox()[1]==4.5
    o.start();o.put(OBJ+388,1);o.field(52,25);o.field(56,17);o.field(372,100);o.field(376,200)
    o.call(0x82519878)
    assert halfbox()==[25,17]
    print(f'PASS P14 controllers=6 spawn ticks={count} ray directions=29 circle probes={circles} base knife launches=2, state 1, widths 0/4/7. Standalone collision probes 5/6.')
if __name__=='__main__':main(*sys.argv[1:])
