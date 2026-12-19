"""Host-only P14 comparison. Run with the supplied private game data.

The executable and tables stay on the local machine. The original function
executes in Unicorn. Input, shot handles, stats and audio use test callbacks.
The function selects the soul type, reads the cost, compares the current MP,
starts/stops a shot and computes the signed MP delta itself.
"""
from hashlib import sha256
from io import BytesIO
from pathlib import Path
from struct import pack, unpack, iter_unpack
import os
import sys
from elftools.elf.elffile import ELFFile
from unicorn import Uc, UC_ARCH_ARM64, UC_MODE_ARM, UC_HOOK_CODE
from unicorn.arm64_const import (UC_ARM64_REG_X0, UC_ARM64_REG_X1, UC_ARM64_REG_LR,
    UC_ARM64_REG_PC, UC_ARM64_REG_SP, UC_ARM64_REG_FPCR, UC_ARM64_REG_FPSR)
from export import FAMILIES,merge,skill_rows

HASH='6fdeba9bb2c4332cc25e806f8ece6076bd25e4590ff837efd29fa70a9a37b6d9'
BASE,CTX,SP,EXIT,CB=0x100000000,0x4100000,0x4200000,0x4300000,0x4400000
ACTOR,STATS,TABLE,ITEM,INPUT,HANDLE=0x2000,0x3000,0x4000,0x5000,0x6000,0x6800
RET=pack('<I',0xd65f03c0)
SLOTS=(144,148,556,564,568,576,648,1084,1116)
DIRECT={'__savegprlr_25','__restgprlr_25','__savegprlr_27','__restgprlr_27',
        'sub_823C8BE8','sub_8246EC00','sub_8246EA48','sub_8246D8E8',
        'sub_8246E3B0','sub_8246E328','sub_8246EDE0','sub_8246BC80',
        'sub_8246EB20','sub_8246E440','sub_8246E7A0'}
# (category, original shot class, pointer relative to 0x82920000)
LOOKUP={b'SWPN':(5,1,-9876),b'SOUL':(6,0,-9836),b'DKMG':(7,2,-9860),
        b'LERN':(8,8,-9848),b'GLYP':(9,3,-9856),b'SPRT':(10,6,-9828),b'BST4':(11,7,-9864)}
EXTERNAL={'sub_823CA6D8','sub_82487E28','sub_82487E90','sub_82448730','sub_82487EF8',
          'sub_82453960','_ZN3rex7runtime23ResolveIndirectFunctionEj'}

class Oracle:
    direct,external_calls,slots=DIRECT,EXTERNAL,SLOTS
    def __init__(self,image,tables):
        assert sha256(image).hexdigest()==HASH
        self.vm=u=Uc(UC_ARCH_ARM64,UC_MODE_ARM)
        for start,size in ((0,0x2400000),(CTX,0x1000),(SP-0x10000,0x10000),(EXIT,0x1000),
                           (CB,0x1000),(BASE,0x30000),(BASE+0x82102000,0x5000),
                           (BASE+0x821C6000,0x1000),(BASE+0x821D4000,0x1000),
                           (BASE+0x821DE000,0x1000),
                           (BASE+0x8291D000,0x1000)):
            u.mem_map(start,size)
        elf=ELFFile(BytesIO(image))
        for seg in elf.iter_segments():
            if seg['p_type']=='PT_LOAD':
                u.mem_write(seg['p_vaddr'],seg.data())
        names=[];dest=[]
        strings=elf.get_section_by_name('.dynstr').data()
        for o,_,_,_,pc,_ in iter_unpack('<IBBHQQ',elf.get_section_by_name('.dynsym').data()):
            names.append(strings[o:strings.find(b'\0',o)].decode())
            dest.append(pc)
        self.entry=dest[names.index('sub_824501D0')]
        self.cost=dest[names.index('sub_823CA298')]
        self.power=dest[names.index('sub_82533878')]
        self.interval=dest[names.index('sub_82533C60')]
        first=elf.get_section_by_name('.plt')['sh_addr']+32
        for i,(_,info,_) in enumerate(iter_unpack('<QQq',elf.get_section_by_name('.rela.plt').data())):
            k=info>>32;name=names[k];pc=first+16*i
            if name in self.direct:
                jump=dest[k]-pc
                assert dest[k] and jump%4==0 and abs(jump)<1<<27
                u.mem_write(pc,pack('<I',0x14000000|((jump//4)&0x3ffffff)))
            if name in self.external_calls:
                self.stub(pc,name)
        # Flat table fixture lets the original lookup read base and DLC
        # records through one contiguous allocation, with original indexes.
        for p,v in ((ACTOR+2340,STATS),(ACTOR+2504,ITEM),(STATS,TABLE),(0x82920000-9868,0x7000)):
            self.put(p,v)
        for tag,(category,_,offset) in LOOKUP.items():
            rows=tables[tag]
            owner=0x7000+256*category
            data=0x10000+8192*category
            self.put(0x82920000+offset,owner)
            self.put(owner+4,owner+64)
            self.put(owner+64+16,data)
            self.put(data+8,max(rows)+1)
            for j,record in rows.items():
                assert 20+(j+1)*len(record)<=8192
                u.mem_write(BASE+data+20+len(record)*j,record)
        for v in self.slots:
            self.put(TABLE+v,v)
            self.stub(CB+v,v)
        for j,v in enumerate((0,1,41,51,551,1551,1651,1851,1861,2061,2161,2211,2221,2321,7321,8321,8331)):
            self.put(0x821D4878+4*j,v)
        # Original 1.0 homogeneous scalar. Recovery delays aren't compared.
        u.mem_write(BASE+0x82102fdc,pack('>f',1.))
        u.mem_write(BASE+0x821d4848,pack('>f',1/60))
    def put(self,addr,v):
        self.vm.mem_write(BASE+addr,pack('>I',v))
    def stub(self,addr,name):
        self.vm.mem_write(addr,RET)
        self.vm.hook_add(UC_HOOK_CODE,self.external,user_data=name,begin=addr,end=addr)
    def external(self,u,pc,size,name):
        def result(n):u.mem_write(CTX,pack('<Q',n))
        if name=='_ZN3rex7runtime23ResolveIndirectFunctionEj':
            slot=u.reg_read(UC_ARM64_REG_X0)
            assert slot in self.slots
            u.reg_write(UC_ARM64_REG_X0,CB+slot)
            return
        assert u.reg_read(UC_ARM64_REG_X0)==CTX and u.reg_read(UC_ARM64_REG_X1)==BASE
        if name==144:u.mem_write(CTX+0x158,pack('<d',self.mp))
        if name==148:self.change.append(unpack('<d',u.mem_read(CTX+0x158,8))[0])
        if name==1084:result(INPUT)
        if name in (568,576,648,1116,'sub_823CA6D8'):result(1)
        if name=='sub_82487EF8':result(HANDLE)
        if name=='sub_82487E28':self.stopped=True
    def tick(self,row,mp,dt,active,pressed):
        u=self.vm
        self.mp=mp;self.change=[];self.stopped=False
        self.put(ITEM+48,1651+row)
        self.put(INPUT+4,256 if pressed else 0)
        self.put(ACTOR+2688,HANDLE if active else 0)
        self.put(ACTOR+2692,0)
        self.put(ACTOR+2696,row if active else 0xffffffff)
        self.run(self.entry,ACTOR,0,dt)
        live=unpack('>I',u.mem_read(BASE+ACTOR+2688,4))[0]
        assert live in (0,HANDLE)
        return bool(live),self.stopped,self.change
    def run(self,entry,r3,r4,dt=0,r5=0,registers=None):
        u=self.vm
        u.mem_write(CTX,bytes(4096))
        u.mem_write(CTX,pack('<Q',r3))
        u.mem_write(CTX+32,pack('<Q',r4))
        u.mem_write(CTX+40,pack('<Q',r5))
        u.mem_write(CTX+16,pack('<Q',0xf000))
        u.mem_write(CTX+256,pack('<Q',0x82101000))
        u.mem_write(CTX+0x158,pack('<d',dt))
        if registers:registers(u)
        for r,v in ((UC_ARM64_REG_X0,CTX),(UC_ARM64_REG_X1,BASE),
                    (UC_ARM64_REG_LR,EXIT),(UC_ARM64_REG_SP,SP),
                    (UC_ARM64_REG_FPCR,0),(UC_ARM64_REG_FPSR,0)):
            u.reg_write(r,v)
        u.emu_start(entry,EXIT,count=20000)
        assert u.reg_read(UC_ARM64_REG_PC)==EXIT and u.reg_read(UC_ARM64_REG_SP)==SP
        assert unpack('<Q',u.mem_read(CTX+16,8))[0]==0xf000
        return unpack('<I',u.mem_read(CTX,4))[0],unpack('<d',u.mem_read(CTX+0x158,8))[0]

def main(data,dlc):
    tables=merge([p.read_bytes() for p in [*sorted((data/'player').glob('*set.dat')),
                  *sorted(dlc.glob('*/data/item/*.dat'))]])
    rows=tables[b'SOUL']
    path=Path(os.environ.get('P14', str(Path(__file__).resolve().parents[1]/'private/tools/p14/merged.so')))
    oracle=Oracle(path.read_bytes(),tables)
    compiled={r[0]:r for r in skill_rows(tables)}
    checks=0
    for tag,(category,kind,_) in LOOKUP.items():
        for j in tables[tag]:
            sid=FAMILIES[tag][1]+j
            power,cost,interval=compiled[sid][3:6]
            assert oracle.run(oracle.cost,category,j)[0]==cost,sid
            assert oracle.run(oracle.power,kind,j)[1]==power,sid
            assert abs(oracle.run(oracle.interval,kind,j)[1]*60-interval)<.0001,sid
            checks+=1
    assert checks==157
    print(f'PASS P14 base power, MP field and interval rows={checks} classes={len(LOOKUP)} calls={checks*3}')
    n=channels=0
    for i,record in sorted(rows.items()):
        kind=int.from_bytes(record[12:14],'big')
        rate=int.from_bytes(record[42:44],'big')
        if kind not in (5,9,14):
            assert oracle.tick(i,100,1/60,False,True)==(False,False,[])
            n+=1
            continue
        channels+=1
        assert record[48:50]==b'\0\x17' and 0<rate<=60
        for dt in (1/30,1/60,1/120,.75):
            for mp in (0,.01,.125,.9,1,2,100):
                for active in (False,True):
                    for press in (False,True):
                        live,stop,delta=oracle.tick(i,mp,dt,active,press)
                        debit=rate*dt
                        start=not active and press and mp>=max(1,debit)
                        expect=(start or (active and not press)) and mp>=debit
                        assert live==expect and stop==(active and not expect),(i,mp,dt,active,press,live,stop)
                        assert (len(delta)==1 and abs(delta[0]+debit)<1e-6) if expect else not delta
                        n+=1
    assert channels==13
    print(f'PASS P14 sub_824501D0 rows={len(rows)} metered={channels} calls={n}')
if __name__=='__main__':
    if not __debug__:raise RuntimeError('enable assertions')
    main(*map(Path,sys.argv[1:]))
