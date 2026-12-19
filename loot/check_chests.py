"""P14 offline check of eligible one-entry weighted pools and fallback behavior.

Run from repo root with private/tools/reference.py and the verified P14
library. The item category boundaries and random roll are synthetic. This does
not read the original runtime palette table or simulate online inventory.
"""
from pathlib import Path
import os
import struct
import sys
from io import BytesIO
sys.path.insert(0,os.environ.get('HOD_TOOLS',str(Path(__file__).resolve().parents[1]/'private/tools')))
import reference as ref
from unicorn import UC_HOOK_CODE
from unicorn.arm64_const import (UC_ARM64_REG_X0,UC_ARM64_REG_X1,UC_ARM64_REG_LR,
    UC_ARM64_REG_SP,UC_ARM64_REG_PC)

def main():
    if not __debug__:raise RuntimeError('enable assertions')
    image=ref.load()
    ref.FRAMES.update({'__savegprlr_28','__restgprlr_28'})
    oracle=ref.Reference(image)
    m=oracle.u
    elf=ref.ELFFile(BytesIO(image))
    sym=elf.get_section_by_name('.dynsym')
    entry=sym.get_symbol_by_name('sub_823AA6D8')[0]['st_value']
    first=elf.get_section_by_name('.plt')['sh_addr']+32
    rolls=[]
    def random_stub(u,pc,size,data):
        assert u.reg_read(UC_ARM64_REG_X0)==ref.CTX
        bound=struct.unpack('<Q',u.mem_read(ref.CTX+32,8))[0]
        assert bound==(1 if rolls else 10000),bound
        value=roll if not rolls else 0
        rolls.append(value)
        u.mem_write(ref.CTX,struct.pack('<Q',value))
    for i,rel in enumerate(elf.get_section_by_name('.rela.plt').iter_relocations()):
        if sym.get_symbol(rel['r_info_sym']).name=='sub_825C08C8':
            offset=first+16*i
            m.mem_write(offset,struct.pack('<I',0xd65f03c0))
            m.hook_add(UC_HOOK_CODE,random_stub,begin=offset,end=offset)
            break
    else:raise ValueError('missing random service')
    def store(addr,*values):
        m.mem_write(ref.BASE+addr,struct.pack('>'+str(len(values))+'I',*values))
    m.mem_map(ref.BASE+0x821d4000,4096)
    # Use an illustrative category-1 resolver with an unmistakable ID.
    store(0x821d4878,*[i*128 for i in range(17)])
    obj=ref.DATA
    trials=0
    for bonus in (0,1,2):
        for roll in (0,1,2499,2500,4999,5000,9999):
            for fallback in (False,True):
                m.mem_write(ref.CTX,bytes(4096))
                m.mem_write(ref.CTX+16,struct.pack('<Q',ref.GSP))
                m.mem_write(ref.CTX,struct.pack('<Q',obj))
                store(obj+260,1)
                store(obj+268,obj+1024,obj+1028+(4 if fallback else 0))
                store(obj+300,bonus,0,0)
                store(obj+1024,obj+2048,obj+2056)
                store(obj+2048,132,10000,133,0)
                for reg,value in ((UC_ARM64_REG_X0,ref.CTX),(UC_ARM64_REG_X1,ref.BASE),
                                  (UC_ARM64_REG_LR,ref.STOP),(UC_ARM64_REG_SP,ref.SP)):
                    m.reg_write(reg,value)
                rolls.clear()
                m.emu_start(entry,ref.STOP,count=100000)
                assert m.reg_read(UC_ARM64_REG_PC)==ref.STOP
                got=struct.unpack('<I',m.mem_read(ref.CTX,4))[0]
                accepted=roll<10000//(1<<bonus)
                assert got==(132 if accepted or not fallback else 133)
                trials+=1
    print('PASS P14',trials,'one-candidate and fallback cases with synthetic category and explicit rolls')
if __name__=='__main__':main()
