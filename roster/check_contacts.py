"""Host probes for local co-op proximity and Water of Life events."""
from io import BytesIO
from struct import pack,unpack
from elftools.elf.elffile import ELFFile
from check_channels import ACTOR,STATS,INPUT,BASE,CTX

def contacts(parent,peer,state):
    class Contacts(parent):
        direct=parent.direct|{'__savegprlr_21','__restgprlr_21','__savegprlr_23','__restgprlr_23',
                            '__savefpr_27','__restfpr_27','sub_8244FBC0','sub_82449450'}
        external_calls=parent.external_calls|{'sub_82448998','sub_82223348','sub_82454840',
            'sub_82454750','sub_82453918','sub_82227480','sub_8243F6D0','sub_823784C8',
            'sub_8244ECE0','sub_8244E608','sub_8224AFA8'}
        slots=parent.slots+(156,160,168,516,652,948,952,960,964,1000)
        def __init__(self,image,tables,matrix):
            super().__init__(image,tables,matrix)
            sym=ELFFile(BytesIO(image)).get_section_by_name('.dynsym')
            self.approach=sym.get_symbol_by_name('sub_8244F608')[0]['st_value']
            self.water=sym.get_symbol_by_name('sub_8244E798')[0]['st_value']
            self.death=sym.get_symbol_by_name('sub_8244EAB0')[0]['st_value']
            for page in (0x821bf000,0x821cb000,0x821c0000,0x821d8000,0x821d9000):
                self.vm.mem_map(BASE+page,0x1000)
            for p,v in [(0x82900000-8392,8),(0x821c0000-1472,.2),(0x821d0000-17776,24),
                        (0x821c0000+808,8),(0x821e0000-30976,5),(0x821e0000-30976+2104,2)]:
                self.vm.mem_write(BASE+p,pack('>f',v))
            self.put(0x82920000-9880,0x9400)
            self.put(0x9400+20,0x9480)
            self.put(0x9480,5)
            self.put(0x9484,7)
            self.put(ACTOR+4,5)
            self.put(ACTOR+2352,1)
            self.put(peer+2672,5)
            self.vm.mem_write(BASE+peer+2664,b'\x01')
            self.mana={STATS:60,state:60}
            self.ids={STATS:1,state:2}
            self.peerState=1;self.skeleton=False;self.down=False
            self.facing=1
            self.requests=[];self.notifications=[];self.switch=[];self.timers=[]
            self.mode=0
        def external(self,u,pc,size,name):
            def get(n):return unpack('<I',u.mem_read(CTX+8*n if n!=3 else CTX,4))[0]
            def result(n):u.mem_write(CTX,pack('<Q',n))
            if name=='sub_82448998':
                pos=(100,200) if get(3)==ACTOR else self.pos
                u.mem_write(BASE+get(4),pack('>4f',*pos,0,1))
                result(get(4))
            elif name=='sub_82223348':
                self.put(0xa000+4024,self.mode)
                result(0xa000)
            elif name in (652,948,952,964,1000):result(0)
            elif name==960:result(1 if get(3)==STATS else self.peerState)
            elif name==168:result(int(get(3)==state and self.skeleton))
            elif name==156:result(int(get(3)==state and self.down))
            elif name==516:self.requests.append((get(4),get(5),get(6)))
            elif name in ('sub_82453960','sub_82453918'):self.notifications.append(get(4))
            elif name in ('sub_82454840','sub_82454750','sub_82227480','sub_823784C8','sub_8244E608'):pass
            elif name in (160,'sub_8243F6D0'):result(1)
            elif name=='sub_8244ECE0':self.switch.append(get(4))
            elif name=='sub_8224AFA8':
                self.timers.append((get(4),unpack('<d',u.mem_read(CTX+0x158,8))[0]))
            else:super().external(u,pc,size,name)
        def word(self,k):
            return unpack('>I',self.vm.mem_read(BASE+ACTOR+k,4))[0]
        def checkContacts(self):
            self.mana={STATS:60,state:60}
            self.ids={STATS:1,state:2}
            trials=revivals=0
            for dx in (-25,-24,0,24,25):
                for dy in (-9,-8,0,8,9):
                    self.pos=(100+dx,200+dy)
                    inside=abs(dx)<=24 and abs(dy)<=8
                    for self.peerState in (1,34):
                        self.skeleton=False;self.down=False
                        self.put(ACTOR+2668,0)
                        self.put(ACTOR+2852,8192)
                        self.requests=[]
                        for _ in range(11):self.run(self.approach,ACTOR,0,1/60)
                        assert not self.requests
                        self.run(self.approach,ACTOR,0,1/60)
                        expected=[(int(self.peerState!=34),int(dx<=0),2)] if inside else []
                        if inside and not dx and self.peerState==34:expected=[(0,0,2)]
                        assert self.requests==expected,(dx,dy,self.requests,expected)
                        trials+=1
                    for self.skeleton,self.down in ((False,False),(True,False),(True,True)):
                        for available in (0,1):
                            for flag in (8192,16384):
                                self.put(ACTOR+2684,available)
                                self.put(ACTOR+2852,flag)
                                self.put(ACTOR+2728,0)
                                self.notifications=[]
                                self.run(self.water,ACTOR,0,1/60)
                                success=inside and self.skeleton and not self.down and available and flag==16384
                                assert self.word(2684)==available-int(success)
                                assert self.word(2728)==(4 if success else 0)
                                assert self.notifications==([97,391] if success else [])
                                if success:assert self.word(2740)==2343 and self.word(2744)==7
                                revivals+=1
            for self.mode in (0,2):
                self.switch=[];self.timers=[]
                self.put(ACTOR+2680,0)
                for _ in range(15):self.run(self.death,ACTOR,0,.125)
                assert not self.switch
                self.run(self.death,ACTOR,0,.125)
                assert self.switch==[int(self.mode!=2)] and self.timers==[(1,5),(2,5),(4,5)]
            print(f'PASS P14 proximity/timing={trials} Water of Life={revivals} death transitions=2')
    return Contacts
