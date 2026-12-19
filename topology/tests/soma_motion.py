"""Offline P14 motion integration probe, with synthetic input and constants.

The DLL's guest memory is not supplied by the linker. Test parameter values
are chosen solely to distinguish update ordering and are not game defaults.
"""
import hashlib
from io import BytesIO
import os
from pathlib import Path
from struct import pack, unpack, iter_unpack
from zipfile import ZipFile
from elftools.elf.elffile import ELFFile
from unicorn import Uc, UC_ARCH_ARM64, UC_MODE_ARM
from unicorn.arm64_const import UC_ARM64_REG_X0, UC_ARM64_REG_X1, UC_ARM64_REG_SP, UC_ARM64_REG_PC

ROOT = Path(__file__).resolve().parents[2]
with ZipFile(os.environ.get('P14_APK', ROOT/'private/tools/p14/stage.apk')) as apk:
    image = apk.read('lib/arm64-v8a/libharmonyrecomp_dllSoma.so')
assert hashlib.sha256(image).hexdigest() == 'cb694a026ff2948e9f656ae99b1a23152c05ced1a60815167d369018045a55f3'
elf = ELFFile(BytesIO(image))
data = elf.get_section_by_name('.data')
slot = data['sh_addr'] + data.data().index(pack('<I',0x830a7e40))
rela = {o:v for o,kind,v in iter_unpack('<QQq',elf.get_section_by_name('.rela.dyn').data())}
entry = rela[slot+8]
assert entry == 0x2c328
end = 0x2c698  # first instruction after velocity cap and before status counters
base,ctx,sp,obj = 0x100000000,0x4100000,0x4200000,0x5000
u=Uc(UC_ARCH_ARM64,UC_MODE_ARM)
for start,size in ((0,0xa0000),(base,65536),(base+0x83090000,65536),
                   (ctx,4096),(sp-65536,65536)):
    u.mem_map(start,size)
for seg in elf.iter_segments():
    if seg['p_type']=='PT_LOAD':
        u.mem_write(seg['p_vaddr'],seg.data())

def probe(dt,vx,vy,ax,ay,cap):
    u.mem_write(base+obj+328,pack('>6f',400,2352,vx,vy,ax,ay))
    u.mem_write(base+0x83090000+8808,pack('>f',cap))
    u.mem_write(ctx,bytes(4096))
    u.mem_write(ctx,pack('<QQQ',obj,0,65536))
    u.mem_write(ctx+0x158,pack('<d',dt))
    u.reg_write(UC_ARM64_REG_X0,ctx)
    u.reg_write(UC_ARM64_REG_X1,base)
    u.reg_write(UC_ARM64_REG_SP,sp)
    u.emu_start(entry,end,count=5000)
    assert u.reg_read(UC_ARM64_REG_PC)==end
    x,y,vx1,vy1,ax1,ay1=unpack('>6f',u.mem_read(base+obj+328,24))
    assert (x,y)==(400+dt*vx,2352+dt*vy)
    assert (vx1,vy1)==(vx+dt*ax,min(cap,vy+dt*ay))
    assert (ax1,ay1)==(ax,0 if vy+dt*ay>cap else ay)

for dt in (0,0.5,1,1.5,2):
    for vx in (-2.0,0,2.0):
        for vy in (-6.0,0,6.0):
            for cap in (4.0,8.0):
                probe(dt,vx,vy,0.5,0.25,cap)
print('PASS 90 synthetic P14 Soma integration samples, explicit Euler and velocity cap')

def function(guest):
    return rela[data['sh_addr']+data.data().index(pack('<I',guest))+8]
state,owner,control,stop=0x9000,0xa000,0xb000,0xf000
from unicorn.arm64_const import UC_ARM64_REG_LR

def run(guest):
    u.mem_write(ctx,bytes(4096))
    u.mem_write(ctx,pack('<QQQQQ',state,0,65536,0,1))
    u.reg_write(UC_ARM64_REG_X0,ctx)
    u.reg_write(UC_ARM64_REG_X1,base)
    u.reg_write(UC_ARM64_REG_SP,sp)
    u.reg_write(UC_ARM64_REG_LR,stop)
    u.emu_start(function(guest),stop,count=5000)
    assert u.reg_read(UC_ARM64_REG_PC)==stop

u.mem_write(base+state+4,pack('>III',owner,obj,control))
u.mem_write(base+owner+812,pack('>III',0xc000,0xc000,0xc400))
u.mem_write(base+0x83090000+8852,pack('>f',1))
u.mem_write(base+0x83090000+11776,pack('>f',0.125))
for gravity in (.25,.5):
    for first,second in [(-5.0,-4.0),(-3.0,-6.0)]:
        u.mem_write(base+owner+708,pack('>f',gravity))
        u.mem_write(base+state+28,pack('>fff',first,0,second))
        u.mem_write(base+owner+556,pack('>I',1))
        for guest,expected in [(0x830ad858,first),(0x830adc60,second)]:
            run(guest)
            assert unpack('>f',u.mem_read(base+obj+340,4))[0]==expected
            assert unpack('>f',u.mem_read(base+obj+348,4))[0]==gravity
print('PASS 8 synthetic P14 distinct jump impulses and actor gravity samples')
for speed in (1.0,2.0):
    u.mem_write(base+obj+316,pack('>f',speed))
    for boost in (0.0,2.0):
        u.mem_write(base+obj+388,pack('>ff',boost,boost))
        for mask,sign in ((1,-1),(2,1)):
            u.mem_write(base+control,pack('>I',mask))
            u.mem_write(base+obj+336,bytes(16))
            run(0x830ab410)
            assert unpack('>f',u.mem_read(base+obj+336,4))[0]==sign*speed*(1+2*boost*.125)
print('PASS 8 synthetic P14 direction and stat-scaled horizontal motion samples')

# Stop before the first virtual dispatch. Verify the two grounded action
# states that construct a velocity/deceleration pair with separate modifiers.
from unicorn import UC_HOOK_MEM_WRITE
def stop_after_pair(vm,access,ptr,size,value,user):
    vm.emu_stop()
hook=u.hook_add(UC_HOOK_MEM_WRITE,stop_after_pair,begin=base+state+24,end=base+state+24)
for guest,source,mod in [(0x830ac938,8688,400),(0x830acd18,8708,396)]:
    for speed in (1.0,2.0):
        for boost in (0.0,2.0):
            u.mem_write(base+obj+316,pack('>f',speed))
            u.mem_write(base+obj+396,pack('>ff',0,0))
            u.mem_write(base+obj+mod,pack('>f',boost))
            u.mem_write(base+0x83090000+source,pack('>ff',-2.0,0.25))
            u.mem_write(ctx,bytes(4096))
            u.mem_write(ctx,pack('<QQQ',state,0,65536))
            u.reg_write(UC_ARM64_REG_X0,ctx)
            u.reg_write(UC_ARM64_REG_X1,base)
            u.reg_write(UC_ARM64_REG_SP,sp)
            u.emu_start(function(guest),stop,count=5000)
            k=speed*(1+boost*.125)
            assert unpack('>ff',u.mem_read(base+state+20,8))==(-2*k,.25*k)
print('PASS 8 synthetic P14 action impulse and deceleration pairs')
