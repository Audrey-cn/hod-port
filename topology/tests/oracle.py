"""Optional offline comparison against the verified P14 ARM64 collision routines.

Runs empty-dynamic-object static probes in Unicorn. Use python3 -B, STAGE and
optionally P14 per private/tools/reference.py. No title data is written to disk.
"""
import os
import struct
import subprocess
import sys
from io import BytesIO
from pathlib import Path

import reference as p
from unicorn.arm64_const import UC_ARM64_REG_X0, UC_ARM64_REG_X1, UC_ARM64_REG_LR, UC_ARM64_REG_SP, UC_ARM64_REG_PC


def setup():
    blob = p.load()
    elf = p.ELFFile(BytesIO(blob))
    syms = elf.get_section_by_name('.dynsym')
    p.FRAMES.update({'sub_823C31D8', 'sub_823C3F30'})
    for n in range(22,32):
        p.FRAMES.update({f'__savegprlr_{n}', f'__restgprlr_{n}'})
    u = p.Reference(blob).u
    def addr(name):
        return syms.get_symbol_by_name('sub_823C'+name)[0]['st_value']
    # Return a null dynamic hit handle. All static resolution still runs.
    u.mem_write(addr('3F30'),struct.pack('<II',0xf900001f,0xd65f03c0))
    u.mem_write(p.BASE+0x8291d918,struct.pack('>I',0x5000))
    u.mem_write(p.BASE+0x5010,struct.pack('>III',p.DATA,p.DATA+16,0))
    # Isolate one terrain cell in row 1 of a three-row vertical strip.
    u.mem_write(p.BASE+p.DATA,struct.pack('>4sHHII6B',b'*HT*',1,3,16,0,0,0,0,0,0,0))
    fn = {k: addr(k) for k in ('31D8','2D80','29C8')}
    def call(entry,r3,r4,r5=0,r6=0):
        u.mem_write(p.CTX,struct.pack('<QQQQQQQ',r3,0,p.GSP,0,r4,r5,r6))
        for r,v in ((UC_ARM64_REG_X0,p.CTX),(UC_ARM64_REG_X1,p.BASE),
                    (UC_ARM64_REG_LR,p.STOP),(UC_ARM64_REG_SP,p.SP)):
            u.reg_write(r,v)
        u.emu_start(fn[entry],p.STOP,count=5000)
        assert u.reg_read(UC_ARM64_REG_PC)==p.STOP and u.reg_read(UC_ARM64_REG_SP)==p.SP
        return struct.unpack('<i',u.mem_read(p.CTX,4))[0]
    return call, u


def main():
    assert __debug__
    call,u = setup()
    kinds = set()
    for f in Path(os.environ['STAGE']).glob('*.hit2'):
        blob = f.read_bytes()
        kinds.update(blob[int.from_bytes(blob[8:12],'big')+1::2])
    assert len(kinds) >= 32
    assert len(sys.argv)==2, "pass the compiled probe executable"
    process = subprocess.run([sys.argv[1]], check=True, capture_output=True, text=True,
                             input=' '.join(map(str,sorted(kinds))))
    lines = iter(process.stdout.splitlines())
    total = 0
    for t in sorted(kinds):
        u.mem_write(p.BASE+p.DATA+19,bytes([t]))
        assert call('31D8',0x5000,0,16)==t
        for x in range(16):
            down = [call('2D80',x,y) for y in range(16,32)]
            up = [call('29C8',x,y) for y in range(16,32)]
            drop = [call('2D80',x,y,0,1) for y in range(16,32)]
            ground = next((16+i for i,d in enumerate(down) if d<0),-1)
            for i in range(16):
                native = tuple(map(int,next(lines).split()))
                expected = (t,x,i+16,down[i],up[i],drop[i],ground,int(up[i]>0))
                assert native == expected,(native,expected)
            total+=48
    assert next(lines,None) is None
    print('PASS P14 static terrain',len(kinds),'types',total,'signed penetration checks')


if __name__=='__main__':
    main()
