"""Read-only, offline P14 ARM64 oracle for native stage placement import.

Set STAGE to the original data/stage directory. Optionally set P14 to the
verified P14 APK or its uncompressed ARM64 main library. The only output file
contains private, title-derived callback arguments. Never include it in a delta.
"""
from collections import Counter
import hashlib
from io import BytesIO
import os
from pathlib import Path
import struct
import zipfile

from elftools.elf.elffile import ELFFile
from unicorn import Uc, UC_ARCH_ARM64, UC_MODE_ARM, UC_HOOK_CODE
from unicorn.arm64_const import (UC_ARM64_REG_X0, UC_ARM64_REG_X1, UC_ARM64_REG_LR,
    UC_ARM64_REG_PC, UC_ARM64_REG_SP, UC_ARM64_REG_FPCR, UC_ARM64_REG_FPSR)

HERE = Path(__file__).resolve().parent
DIGEST = '6fdeba9bb2c4332cc25e806f8ece6076bd25e4590ff837efd29fa70a9a37b6d9'
BASE, CTX, SP, STOP = 0x100000000, 0x4100000, 0x4200000, 0x4300000
DATA, GSP = 0x20000, 0x10000
CALLS = {'sub_82377770': 'A', 'sub_8224C8B8': 'B', 'sub_8224C478': 'C'}
SETUP = {'sub_82594CA8', 'sub_8243F6D0'}
FRAMES = {'__savegprlr_26', '__restgprlr_26'}


def load():
    source = Path(os.environ.get('P14', HERE.parents[1] / 'private/tools/p14/merged.so'))
    if zipfile.is_zipfile(source):
        with zipfile.ZipFile(source) as archive:
            data = archive.read('lib/arm64-v8a/libmain.so')
    else:
        data = source.read_bytes()
    if hashlib.sha256(data).hexdigest() != DIGEST:
        raise ValueError('Unexpected ARM64 main library, P14 required')
    return data


def signed(v):
    return (v ^ 0x80000000) - 0x80000000


class Reference:
    def __init__(self, image):
        u = self.u = Uc(UC_ARCH_ARM64, UC_MODE_ARM)
        for start, size in ((0, 0x2400000), (CTX, 4096), (SP-65536, 65536),
                            (STOP, 4096), (BASE, GSP), (BASE+DATA, 65536),
                            (BASE+0x8291D000, 4096)):
            u.mem_map(start, size)
        elf = ELFFile(BytesIO(image))
        for seg in elf.iter_segments():
            if seg['p_type']=='PT_LOAD':
                u.mem_write(seg['p_vaddr'], seg.data())
        sym = elf.get_section_by_name('.dynsym')
        self.entry = sym.get_symbol_by_name('sub_82594D80')[0]['st_value']
        # Recreate locally defined ELF data bindings, especially VectorMaskL.
        # An unresolved mask would silently shuffle the float source bytes.
        for offset, info, addend in struct.iter_unpack('<QQq',elf.get_section_by_name('.rela.dyn').data()):
            if info & 0xffffffff == 1025:
                address = sym.get_symbol(info >> 32)['st_value']
                if address:
                    u.mem_write(offset,struct.pack('<Q',address+addend))
        self.sites = {}
        first = elf.get_section_by_name('.plt')['sh_addr'] + 32
        for i, rel in enumerate(elf.get_section_by_name('.rela.plt').iter_relocations()):
            name = sym.get_symbol(rel['r_info_sym']).name
            pc = first + 16*i
            if name in FRAMES:
                dest = sym.get_symbol_by_name(name)[0]['st_value']
                assert not (dest-pc)%4 and abs(dest-pc) < 1<<27
                u.mem_write(pc, struct.pack('<I', 0x14000000 | (((dest-pc)//4)&0x3ffffff)))
            if name in CALLS or name in SETUP:
                self.sites[pc] = name
                u.mem_write(pc, struct.pack('<I', 0xd65f03c0))
                u.hook_add(UC_HOOK_CODE, self.callback, begin=pc, end=pc)
        assert set(self.sites.values()) == SETUP | set(CALLS)
        # The two non-null manager references guard the exposed callbacks.
        # No dereference takes place inside their synthetic callees.
        for offset in (0x8291D8FC, 0x8291D8F4):
            u.mem_write(BASE+offset, struct.pack('>I', 0x5000))

    def callback(self, u, pc, size, _):
        assert u.reg_read(UC_ARM64_REG_X0)==CTX and u.reg_read(UC_ARM64_REG_X1)==BASE
        name = self.sites[pc]
        if name in SETUP:
            self.setup.append(name)
            value = DATA if name=='sub_82594CA8' else self.mode
            u.mem_write(CTX, struct.pack('<Q',value))
            return
        def reg(n):
            return struct.unpack('<I',u.mem_read(CTX+(0 if n==3 else 8*n),4))[0]
        def stage_bytes(offset,n):
            assert DATA<=offset and offset+n<=DATA+self.length
            return bytes(u.mem_read(BASE+offset,n)) if n else b''
        def vec(n):
            pointer = reg(n)
            assert GSP-320 <= pointer <= GSP-8
            pair = struct.unpack('>ff',u.mem_read(BASE+pointer,8))
            assert all(x.is_integer() for x in pair)
            return tuple(map(int,pair))
        kind = CALLS[name]
        key = stage_bytes(reg(3),26 if kind=='A' else 24)
        assert b'\0' in key
        key = key.split(b'\0',1)[0].hex() or '-'
        if kind=='A':
            values = (signed(reg(4)), signed(reg(5)), stage_bytes(reg(6),reg(7)).hex() or '-')
        elif kind=='B':
            values = (*vec(4), *vec(5), reg(6), reg(7), reg(8), reg(9))
        else:
            values = (signed(reg(4)), signed(reg(5)), reg(6), reg(7), reg(8))
        self.rows.append(' '.join(map(str,(self.name,self.mode,kind,key,*values))))

    def run(self,path,mode):
        self.mode, self.name, self.rows, self.setup = mode,path.name,[],[]
        u = self.u
        blob = path.read_bytes()
        self.length = len(blob)
        assert 32 <= self.length <= 65536
        u.mem_write(BASE+DATA,blob.ljust(65536,b'\0'))
        u.mem_write(CTX,bytes(4096))
        u.mem_write(BASE+GSP-4096,bytes(4096))
        u.mem_write(CTX+16,struct.pack('<Q',GSP))
        u.mem_write(CTX+256,struct.pack('<Q',0x82101000))
        for r,v in ((UC_ARM64_REG_X0,CTX),(UC_ARM64_REG_X1,BASE),
                    (UC_ARM64_REG_LR,STOP),(UC_ARM64_REG_SP,SP),
                    (UC_ARM64_REG_FPCR,0),(UC_ARM64_REG_FPSR,0)):
            u.reg_write(r,v)
        u.emu_start(self.entry,STOP,count=1000000)
        assert u.reg_read(UC_ARM64_REG_PC)==STOP and u.reg_read(UC_ARM64_REG_SP)==SP
        assert struct.unpack('<Q',u.mem_read(CTX+16,8))[0]==GSP
        assert self.setup==['sub_82594CA8','sub_8243F6D0']
        return self.rows


def main():
    if not __debug__:
        raise RuntimeError('Assertions required')
    stages = sorted(Path(os.environ['STAGE']).glob('*_set*.dat'))
    assert len(stages)==14
    oracle = Reference(load())
    events = [row for path in stages for mode in (0,1) for row in oracle.run(path,mode)]
    counts = Counter((int(row.split()[1]),row.split()[2]) for row in events)
    assert all(counts[m,k] for m in range(2) for k in 'ABC')
    encoded = ('\n'.join(events)+'\n').encode('ascii')
    out = HERE / 'private' / 'expected.txt'
    out.parent.mkdir(mode=0o700,exist_ok=True)
    if out.is_symlink() or out.parent.is_symlink():
        raise ValueError('Expected a private local destination')
    with os.fdopen(os.open(out,os.O_WRONLY|os.O_TRUNC|os.O_CREAT|os.O_NOFOLLOW,0o600),'wb') as f:
        os.fchmod(f.fileno(),0o600)
        f.write(encoded)
    print('PASS P14',DIGEST, 'files',len(stages),'modes',2,'events',len(events))
    for mode in range(2):
        print('mode',mode,*(f'{k}={counts[mode,k]}' for k in 'ABC'))
    print('events sha256',hashlib.sha256(encoded).hexdigest())


if __name__ == '__main__':
    main()
