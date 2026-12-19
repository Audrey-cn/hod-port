"""P14 Glyph Globus release against local DLC data. Only host-side tests."""
from pathlib import Path
from hashlib import sha256
import os,subprocess,sys
from struct import pack,unpack
from check_dual_actor import Module,BASE,CTX,TABLE

SHOT=0x1000
class Globus(Module):
    slots=(412,448,452,460,464,716,720,1172,1176,1196,1204,1404)
    def __init__(self,dlc,reader):
        self.load('dllshotGlyphGlobus','0e5ed33c55d4ccbcc5f27610a0aba2d3f89f7040a6d0731ae869e32941a5b85e',0x84780000)
        image,=dlc.glob('*/dll/shot/dllshotGlyphGlobus.dll')
        raw=image.read_bytes()
        assert sha256(raw).hexdigest()=='b000d9fcb5a02b0dc633dad75b3c9ecb3f72e37709f3199d3d16bccd8f5ca408'
        self.vm.mem_map(BASE+0x84780000,0x40000)
        for start in (0,6144,0x30000,0x31000):
            data=subprocess.check_output([reader,str(start),'512'],input=raw)
            self.vm.mem_write(BASE+0x84780000+start,data)
        self.run(self.pc[0x847a5278],0,0)
        self.put(SHOT,TABLE)
        self.put(SHOT+600,0x6000)
        self.put(SHOT+616,0x7000)
    def external(self,u,pc,size,name):
        if name not in self.slots:return super().external(u,pc,size,name)
        if name==1204:self.extra+=1
        u.mem_write(CTX,pack('<Q',int(name==1404)))
    def fire(self,face,index):
        u=self.vm
        self.extra=0
        self.put(SHOT+540,int(face<0))
        self.put(SHOT+644,index)
        self.put(SHOT+792,1)
        u.mem_write(BASE+SHOT+825,b'\0')
        u.mem_write(BASE+SHOT+92,pack('>ff',500,380))
        self.run(self.pc[0x84791bd0],SHOT,0)
        self.run(self.pc[0x84792160],SHOT,0,1/60)
        x,y,vx,vy=unpack('>ffff',u.mem_read(BASE+SHOT+92,16))
        ttl=unpack('>f',u.mem_read(BASE+SHOT+804,4))[0]
        return self.extra,x,y,vx,vy,ttl

if __name__=='__main__':
    if not __debug__:raise RuntimeError('enable assertions')
    o=Globus(Path(sys.argv[1]),os.environ.get('LOCAL_STAGE_READER', str(Path(__file__).resolve().parents[1]/'private/tools/stage-test')))
    cpp=Path(__file__).parent/'private/check_dual'
    rows=subprocess.check_output([cpp,'globus']).splitlines()
    assert len(rows)==4
    for row in rows:
        a,b,*values=row.split()
        d,i=int(a),int(b)
        extra,*source=o.fire(d,i)
        assert extra==int(i==0)
        assert len(source)==len(values) and all(abs(a-float(b))<.0001 for a,b in zip(source,values))
    print('PASS P14 Glyph Globus two projectiles, offset, velocity and lifetime, mirrored directions')
