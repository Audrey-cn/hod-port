"""Differential test with P14 ARM64 functions. See TREASURE.md for the exact boundary."""
from pathlib import Path
from io import BytesIO
from collections import Counter
import struct, subprocess, sys, os
from treasure import HERE, BASE, KINDS, extract
from export import ORDER, merge
from names import collect
sys.path.insert(0,os.environ.get('HOD_TOOLS',str(HERE.parent / 'private/tools')))
import reference as ref
from unicorn import UC_HOOK_CODE
from unicorn.arm64_const import (UC_ARM64_REG_X0,UC_ARM64_REG_X1,UC_ARM64_REG_LR,UC_ARM64_REG_PC,UC_ARM64_REG_SP)

class Probe:
    def __init__(self,tables):
        image=ref.load()
        ref.FRAMES.update({f'__{side}gprlr_{num}' for side in ('save','rest') for num in (15,27,29)})
        ref.FRAMES.update('sub_'+addr for addr in
            '823C98B0 823C8BE8 8246D740 8246D6A8 8246D8E8 8246E3B0 8246E8E8 8246E328 8246EDE0'.split())
        self.ref=ref.Reference(image)
        m=self.m=self.ref.u
        elf=ref.ELFFile(BytesIO(image))
        sym=elf.get_section_by_name('.dynsym')
        self.entries={name:sym.get_symbol_by_name('sub_'+name)[0]['st_value']
                      for name in ('823C98B0','823A9CD0','8245E2B0','8246E5F0')}
        first=elf.get_section_by_name('.plt')['sh_addr']+32
        self.sites={}
        for i,rel in enumerate(elf.get_section_by_name('.rela.plt').iter_relocations()):
            name=sym.get_symbol(rel['r_info_sym']).name
            if name in {'sub_8245CCE8','sub_8245CD58','sub_825FC4B0','sub_824B96F8','sub_823C98B0','sub_8246E5F0'}:
                pc=first+16*i
                if name!='sub_823C98B0':m.mem_write(pc,struct.pack('<I',0xd65f03c0))
                self.sites[pc]=name
                m.hook_add(UC_HOOK_CODE,self.callback,begin=pc,end=pc)
        assert len(self.sites)==6
        m.mem_map(ref.BASE+0x821d4000,0xb000)
        self.store(0x821d4878,*BASE)
        m.mem_map(ref.BASE+0x828f5000,4096)
        m.mem_map(ref.BASE+0x30000,0x20000)
        self.store(0x82920000-9868,0x8000)
        # Simulate the full installed DLC set as one packed table per class.
        addr=0x30000
        for category,glob in enumerate((9872,9852,9876,9836,9860,9848,9856,9828,9864,9844,9820),3):
            table=tables[KINDS[category][0]]
            handle=0x8000+category*128
            self.store(0x82920000-glob,handle)
            self.store(handle+4,handle+64)
            self.store(handle+64+16,addr)
            self.store(addr+8,len(table))
            blob=b''.join(table[i] for i in range(len(table)))
            m.mem_write(ref.BASE+addr+20,blob)
            addr+=20+len(blob)
        assert addr<0x50000

    def store(self,addr,*data):
        self.m.mem_write(ref.BASE+addr,struct.pack('>'+str(len(data))+'I',*(n&0xffffffff for n in data)))

    def callback(self,m,pc,size,_):
        name=self.sites[pc]
        assert m.reg_read(UC_ARM64_REG_X0)==ref.CTX
        if name=='sub_823C98B0':
            # A synthetic local player supplies only the virtual role id.
            # The original eligibility function still runs in full.
            m.mem_write(ref.CTX+32,struct.pack('<Q',self.role))
            return
        if name=='sub_8246E5F0':
            # Ignore equipment-specific post-processing after stat accumulation.
            m.mem_write(ref.CTX,struct.pack('<Q',0))
            return
        if name=='sub_824B96F8':
            self.awards.append(struct.unpack('>II',m.mem_read(ref.BASE+0x21000,8)))
            return
        v=0x21000 if name=='sub_825FC4B0' else 0x24000
        m.mem_write(ref.CTX,struct.pack('<Q',v))

    def run(self,entry,r3,r4,r5=0):
        m=self.m
        m.mem_write(ref.CTX,bytes(4096))
        m.mem_write(ref.CTX+16,struct.pack('<Q',ref.GSP))
        m.mem_write(ref.CTX,struct.pack('<Q',r3))
        m.mem_write(ref.CTX+32,struct.pack('<Q',r4))
        m.mem_write(ref.CTX+40,struct.pack('<Q',r5))
        for reg,value in ((UC_ARM64_REG_X0,ref.CTX),(UC_ARM64_REG_X1,ref.BASE),
                          (UC_ARM64_REG_LR,ref.STOP),(UC_ARM64_REG_SP,ref.SP)):
            m.reg_write(reg,value)
        m.emu_start(self.entries[entry],ref.STOP,count=3000000)
        assert m.reg_read(UC_ARM64_REG_PC)==ref.STOP and m.reg_read(UC_ARM64_REG_SP)==ref.SP
        return struct.unpack('<I',m.mem_read(ref.CTX,4))[0]

    def armor(self,i):
        self.m.mem_write(ref.BASE+ref.DATA,bytes(512))
        self.run('8245E2B0',i,1,ref.DATA)
        stats=struct.unpack('>5f',self.m.mem_read(ref.BASE+ref.DATA+28,20))
        return self.run('8246E5F0',i,0),tuple(map(int,stats))

    def allowed(self,runtime,role):
        return self.run('823C98B0',runtime,role)

    def extra(self,a,b,role):
        self.role=role
        self.awards=[]
        self.store(ref.DATA+252,a,b,1,0,0x22000,0x22004)
        self.run('823A9CD0',ref.DATA,0)
        assert all(weight==0 for _,weight in self.awards)
        return [item for item,_ in self.awards]

def layouts(data,dlc):
    for path in [*sorted(data.glob('stage/stage*_set*.dat')),*sorted(dlc.glob('*/data/stage/stage*_set*.dat'))]:
        b=path.read_bytes()
        assert b[:4]==b'SSD*'
        start,n=struct.unpack_from('>II',b,16)
        end=start+n
        boxes=[]
        while start<end:
            length=struct.unpack_from('>H',b,start)[0]&0x3fff
            if b[start+6:start+32].split(b'\0')[0]==b'treasureBox':
                row=struct.unpack_from('>'+str(length//4)+'i',b,start+32)
                boxes.append(row)
            start+=32+length
        assert start==end and sum(b[0]==4 for b in boxes)==1
        yield path.name,boxes

def check(data,dlc):
    if not __debug__: raise RuntimeError('enable assertions')
    ids,_,_,pool,extras,attrs=extract(data,dlc)
    names=collect(data,dlc)
    names.update(extras)
    files=[*sorted((data/'player').glob('*set.dat')),*sorted(dlc.glob('*/data/item/*.dat'))]
    tables=merge(f.read_bytes() for f in files)
    probe=Probe(tables)
    armor=[]
    for i,b in sorted(tables[b'GURD'].items()):
        effect,stats=probe.armor(i)
        assert stats==struct.unpack_from('>5h',b,46) and attrs[i]==(effect,stats[4])
        armor.append((551+i,effect,*stats))
    sets=dict(layouts(data,dlc))
    assert len(sets)==22
    probes=[]
    tests=[]
    keys={BASE[i>>16]+(i&0xffff):i for i in ids}
    assert len(keys)==len(ids)
    pairs={(b[2],b[3]) for boxes in sets.values() for b in boxes}
    pairs.update((g,-1) for g,_,_ in pool)
    pairs.update({(9,9),(-1,301),(-1,-1)})
    fallback=Counter()
    for hero,role in enumerate(ORDER):
        allowed=set()
        for key,raw in keys.items():
            v=probe.allowed(key,role)
            assert v in (0,1)
            if v:allowed.add(raw)
            expected=raw if raw>>16==13 else key
            if raw>>16>2:assert expected in names
            probes.append((raw,hero,expected,v))
        pools={}
        for a,b in sorted(pairs):
            rolls=[keys[x] for x in probe.extra(a,b,role)]
            assert all(k in allowed for k in rolls)
            tests.append((a,b,hero,len(rolls),*rolls))
            pools[a,b]=rolls
        for label,boxes in sets.items():
            for box in boxes:
                kind,_,a,b=box[:4]
                weighted=[item for item,w in zip(box[4::2],box[5::2]) if item in allowed and w]
                assert set(box[4::2])<=ids
                if not weighted and not pools[a,b]:
                    fallback[hero]+=1
                if kind==4 and label.startswith('stage00_00_'):
                    assert weighted or pools[a,b]
                    print(label,hero,'weighted',len(weighted),'extra',len(pools[a,b]))
        print('hero',hero,'done',flush=True)
    src=HERE/'check_treasure.cpp'
    exe=HERE/'private/check_treasure'
    subprocess.run(['clang++','-std=c++20','-O1','-Wall','-Wextra','-Werror',
                    '-fsanitize=address,undefined','-fno-sanitize-recover=all',str(src),'-o',str(exe)],check=True)
    cases=[(len(probes),len(tests),len(armor)),*probes,*tests,*armor]
    encoded=''.join(' '.join(map(str,t))+'\n' for t in cases).encode()
    subprocess.run([str(exe)],input=encoded,check=True)
    print('PASS P14 role and pool differential,',len(sets),'layouts,',sum(map(len,sets.values())),
          'boxes. Fallback when both pools empty by hero:',dict(fallback))

if __name__=='__main__':
    check(*map(Path,sys.argv[1:]))
