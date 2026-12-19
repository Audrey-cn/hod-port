"""Compare native unions with local P14 code and the supplied title matrix.

The 324-byte matrix fixture is the base-title 0x821c9cc8 read using the
developer's private image reader. Never derive it from native select().
Only test adapters stand in for the partner handle and actor stat vtables.
"""
from hashlib import sha256
from io import BytesIO
from pathlib import Path
from struct import pack,unpack,iter_unpack
import os,sys,subprocess
from elftools.elf.elffile import ELFFile
from check_channels import Oracle,ACTOR,STATS,TABLE,BASE,CTX
from export import merge,ORDER

PEER,STATE=0x8000,0x9000
class Unions(Oracle):
    direct=Oracle.direct|{'__savegprlr_29','__restgprlr_29','__savegprlr_28','__restgprlr_28',
                        '__savefpr_28','__restfpr_28','sub_8246EF10','sub_8244FA98'}
    external_calls=Oracle.external_calls|{'sub_8245CD58','sub_824486B8'}
    slots=Oracle.slots+(524,)
    def __init__(self,image,tables,matrix):
        super().__init__(image,tables)
        elf=ELFFile(BytesIO(image))
        sym=elf.get_section_by_name('.dynsym')
        # Vector loads shuffle bytes through the title's exported endian mask.
        # Resolve the AArch64 GLOB_DAT pointer, just as the Android loader does.
        for target,info,_ in iter_unpack('<QQq',elf.get_section_by_name('.rela.dyn').data()):
            if info&0xffffffff!=1025:continue
            symbol=sym.get_symbol(info>>32)
            if symbol.name=='_ZN3rex3ppc11VectorMaskLE':
                self.vm.mem_write(target,pack('<Q',symbol['st_value']))
                break
        else:raise AssertionError('P14 vector mask relocation missing')
        self.check=sym.get_symbol_by_name('sub_8244FBC0')[0]['st_value']
        self.activate=sym.get_symbol_by_name('sub_8244FD40')[0]['st_value']
        self.vm.mem_map(BASE+0x821c9000,0x2000)
        self.vm.mem_map(BASE+0x828fd000,0x1000)
        self.vm.mem_write(BASE+0x821c9fb8,matrix)
        self.vm.mem_write(BASE+0x82900000-8396,pack('>f',24))
        owner,rows=0x7c00,0x2c000
        self.put(0x82920000-9824,owner)
        self.put(owner+4,owner+64)
        self.put(owner+64+16,rows)
        self.put(rows+8,len(tables[b'UNON']))
        for j,record in tables[b'UNON'].items():
            self.vm.mem_write(BASE+rows+20+36*j,record)
        self.put(PEER+2340,STATE)
        self.put(STATE,TABLE)
        self.put(ACTOR+2672,7)
        self.vm.mem_write(BASE+ACTOR+2260,pack('>ff',100,200))
        self.pos=(108,204)
    def external(self,u,pc,size,name):
        def get(n):return unpack('<I',u.mem_read(CTX+8*n if n!=3 else CTX,4))[0]
        def result(n):u.mem_write(CTX,pack('<Q',n))
        if name=='sub_8245CD58':
            assert get(3)==7
            result(PEER)
        elif name=='sub_824486B8':
            assert get(3)==PEER
            u.mem_write(BASE+get(4),pack('>4f',*self.pos,0,1))
            result(get(4))
        elif name==144:
            u.mem_write(CTX+0x158,pack('<d',self.mana[get(3)]))
        elif name==576:result(self.ids[get(3)])
        elif name==648:result(self.facing)
        elif name==524:
            self.shots.append((get(4),get(7),get(8),get(10),*unpack('<4d',u.mem_read(CTX+0x158,32))))
        else:super().external(u,pc,size,name)

    def compare(self,first,other,native):
        id,cost,ticks,power,interval=native
        assert self.run(self.power,9,id)[1]==power
        assert abs(self.run(self.interval,9,id)[1]*60-interval)<.0001
        for lead in (0,1):
            a,b=(first,other) if lead else (other,first)
            self.ids={STATS:a,STATE:b}
            self.put(ACTOR+2328,a)
            self.put(PEER+2328,b)
            self.vm.mem_write(BASE+ACTOR+2664,bytes([lead]))
            for ma,mb in ((cost,cost),(cost-1,cost),(cost,cost-1),(100,100)):
                self.mana={STATS:ma,STATE:mb}
                result=self.run(self.check,ACTOR,lead,r5=7)[0]
                assert result==int(min(ma,mb)>=cost),(a,b,ma,mb,result)
            for offset in (-8,0,8):
                self.pos=(100+offset,204)
                self.facing=1
                self.shots=[]
                self.run(self.activate,ACTOR,0)
                assert len(self.shots)==1
                l,face,j,partner,x,y,seconds,mp=self.shots[0]
                assert (l,face,j,partner)==(lead,lead if offset==0 else int(offset<0),id,b),(offset,lead,a,b,self.shots)
                assert (x,y)==(100 if lead else self.pos[0]+(24 if face else -24),200),self.shots
                assert mp==cost and abs(seconds*60-ticks)<.0001,self.shots

def main(data,dlc,table=None):
    if table is not None:
        matrix=table.read_bytes()
    else:
        raw=(data/'../default.xex').read_bytes()
        assert sha256(raw).hexdigest()=='0d625b8143e6f25aca7fa483fbd4b649cd01bcd446bb26b78a0ee25b46e66dd8'
        reader=os.environ.get('LOCAL_STAGE_READER', str(Path(__file__).resolve().parents[1]/'private/tools/stage-test'))
        matrix=subprocess.check_output([reader,str(0x1c9cc8),'81'],input=raw)
    assert len(matrix)==324 and sha256(matrix).hexdigest()=='362d713f51d63a1ef92431b31839be3387facd1b8b8986487bb7f8acd300d2df'
    tables=merge([p.read_bytes() for p in [*sorted((data/'player').glob('*set.dat')),
                  *sorted(dlc.glob('*/data/item/*.dat'))]])
    image=Path(os.environ.get('P14', str(Path(__file__).resolve().parents[1]/'private/tools/p14/merged.so'))).read_bytes()
    from check_contacts import contacts
    oracle=contacts(Unions,PEER,STATE)(image,tables,matrix)
    cpp=Path(__file__).parent/'private/check_dual'
    output=subprocess.check_output([cpp]).splitlines()
    seen=set()
    for row in output:
        a,b,*native=map(int,row.split())
        oracle.compare(a,b,native[:5])
        seen.add((a,b))
    assert len(output)==144 and seen=={(a,b) for a in ORDER for b in ORDER}
    oracle.checkContacts()
    print('PASS P14 dual pairs=144 roles=2 MP boundaries=1152 dispatches=864 power+interval=288')
if __name__=='__main__':
    if not __debug__:raise RuntimeError('enable assertions')
    main(*map(Path,sys.argv[1:]))
