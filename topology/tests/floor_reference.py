"""Check first chapter's moveFloor records against P14's actual ARM64 decoder.

Uses the same local P14 reference as oracle.py, a bounded scratch allocator,
and a preallocated point array. No assets or library bytes are saved.
"""
from io import BytesIO
from pathlib import Path
import os
from struct import pack, unpack, iter_unpack
import sys
import reference as p
from unicorn.arm64_const import UC_ARM64_REG_X0, UC_ARM64_REG_X1, UC_ARM64_REG_SP, UC_ARM64_REG_PC, UC_ARM64_REG_LR


def check():
    assert __debug__
    blob=p.load()
    p.FRAMES.update({'sub_8239CA60','sub_825FC4B0','__savegprlr_25','__restgprlr_25'})
    oracle=p.Reference(blob)
    u=oracle.u
    sym=p.ELFFile(BytesIO(blob)).get_section_by_name('.dynsym')
    def addr(n):
        return sym.get_symbol_by_name('sub_'+n)[0]['st_value']
    u.mem_map(p.BASE+0x828f5000,4096)
    alloc=addr('825FC4B0')
    new=addr('8239BEB8')
    next_target=addr('8239CA60')
    u.mem_write(alloc,pack('<I',0xd65f03c0))
    allocator=0x8000
    def allocate(u,pc,size,ctx):
        nonlocal allocator
        assert unpack('<I',u.mem_read(p.CTX+32,4))[0]==4
        assert allocator < 0x8100
        u.mem_write(p.CTX,pack('<Q',allocator))
        allocator+=4
    u.hook_add(p.UC_HOOK_CODE,allocate,begin=alloc,end=alloc)
    obj=0x5000
    head=0x6000
    def call(address,x=0,y=0,data=b''):
        u.mem_write(p.CTX,bytes(4096))
        u.mem_write(p.CTX,pack('<8Q',obj,0,p.GSP,0,x,y,p.DATA,len(data)))
        if data:
            u.mem_write(p.BASE+p.DATA,data)
        for reg,val in ((UC_ARM64_REG_X0,p.CTX),(UC_ARM64_REG_X1,p.BASE),
                        (UC_ARM64_REG_LR,p.STOP),(UC_ARM64_REG_SP,p.SP)):
            u.reg_write(reg,val)
        u.emu_start(address,p.STOP,count=10000)
        assert u.reg_read(UC_ARM64_REG_PC)==p.STOP
    def get(offset,fmt):
        import struct
        return unpack('>'+fmt,u.mem_read(p.BASE+obj+offset,struct.calcsize('>'+fmt)))
    count=0
    turns=0
    for path in sorted(Path(os.environ['STAGE']).glob('stage00_00_set*.dat')):
        for mode in (0,1):
            for row in oracle.run(path,mode):
                fields=row.split()
                if fields[2]!='A' or fields[3]!=b'moveFloor'.hex():
                    continue
                x,y=map(int,fields[4:6])
                data=bytes.fromhex(fields[6])
                action,loop,one_way,speed,switch=unpack('>5i',data[:20])
                assert not loop and one_way and not switch and speed>0
                points=list(iter_unpack('>ii',data[20:]))
                allocator=0x8000
                u.mem_write(p.BASE+obj,bytes(400))
                u.mem_write(p.BASE+obj+316,pack('>III',head,head,head+256))
                call(new,x,y,data)
                assert get(252,'I')==(action,) and get(260,'I')==(speed,)
                assert get(264,'BBB')==(1,int(not points),1)
                assert get(244,'ff')==(points[0] if points else (x,y))
                assert get(320,'I')==(head+4*len(points),)
                for i,point in enumerate(points):
                    ptr=unpack('>I',u.mem_read(p.BASE+head+4*i,4))[0]
                    assert unpack('>hh',u.mem_read(p.BASE+ptr,4))==point
                n=len(points)
                if n<2:
                    assert get(308,'i')[0] < 0
                else:
                    sequence=list(range(n))+list(range(n-2,0,-1))
                    for _ in range(2):
                        for pos,i in enumerate(sequence):
                            current,target=get(304,'ii')
                            assert current==i and target==sequence[(pos+1)%len(sequence)]
                            u.mem_write(p.BASE+obj+304,pack('>i',target))
                            call(next_target)
                            turns+=1
                count+=1
    assert count==48
    print('PASS P14 platform decode, normal/hard x 2 modes',count,'paths',turns,'waypoint transitions')


if __name__=='__main__':
    check()
