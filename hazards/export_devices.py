"""Build the P23 device atlas exclusively from the supplied game and DLC files."""
from pathlib import Path
import os,struct,sys,zlib
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from hazards.export_props import Prop,write,surface
from export_more import Enemy
from map.export_map import decode_blocks
from PIL import Image
from core.worlds import layers

class Chandelier(Enemy):
    # This COL uses full 8-bit BGR components despite its v6 header.
    def page(self,i,bank):
        page=self.pages[i].copy()
        colors=[]
        for j,(b,g,r,_) in enumerate(struct.iter_unpack('4B',self.col[32+64*bank:96+64*bank])):
            colors.extend((r,g,b,255 if j else 0))
        page.putpalette(bytes(colors),'RGBA')
        return page.convert('RGBA')

def texture(path):
    raw=path.read_bytes()
    h,w=struct.unpack_from('<II',raw,12)
    if not (0<w<=2048 and 0<h<=2048):raise ValueError('invalid device extent')
    if raw[84:88]==b'DXT1':
        b=bytearray(raw)
        struct.pack_into('<6I',b,8,0x1007,h,w,0,0,0)
        return decode_blocks(bytes(b),w,h,b'DXT1')
    encoding='DXT3' if raw[84:88]==b'DXT3' else 'ARGB' if raw[88]==32 else '1555'
    return surface(path,(w,h),encoding)

def export(data,out,dlc):
    root=data/'gimmick'
    sprites={}
    def fixed(index,img,x=0,y=0):
        if index in sprites:raise ValueError('device ID conflict')
        sprites[index]=[(1,(x,y,img))]
    def clip(index,path,action=0):
        actor=Prop(root/path)
        sprites[index]=actor.actions()[action]
    clip(0,'yuka0/p_yuka0.opd')
    clip(1,'yuka0/p_yuka0.opd',1)
    for i in range(3):
        clip(2+i,f'bbrock/p_hd_bbrock0{i}.opd')
    clip(5,'box00/p_box00.opd')
    for i in range(5):
        clip(6+i,'ironma/p_ironma.opd',i)
    for i,frame in enumerate(Chandelier(root/'chand/p_chand0.opd').frames):
        if frame:sprites[11+i]=[(1,Chandelier(root/'chand/p_chand0.opd').render(i))]
    # OPD/CSR for these six action IDs contains editor rulers and numbers.
    # Its extents are authoritative, the color surfaces are in separate ARCs.
    frames=Prop(root/'cell0/p_hd_cell0.opd').frames
    for i in range(6):
        name=f'cell{i//3}_0{(1,0,2)[i%3]}'
        arc=(data/'arc'/(name+'.arc')).read_bytes()
        if struct.unpack_from('>4I',arc)!=(0x19751120,1,1+i//3,0):
            raise ValueError('unexpected cell archive')
        pos,off,size,count=struct.unpack_from('>4I',arc,16)
        if arc[pos:off].split(b'\0')[0] != f'data/gimmick/cell0/{name}.dds'.encode() or off+count>len(arc) or not 128<size<=131072:
            raise ValueError('unexpected cell texture record')
        d=zlib.decompressobj()
        raw=d.decompress(arc[off:off+count],size+1)
        if len(raw)!=size or not d.eof or d.unused_data or d.unconsumed_tail:
            raise ValueError('bad cell texture')
        width=frames[i][0][5]
        if width!=16<<(i%3):raise ValueError('cell size mismatch')
        im=layers(raw,(width*2,width*2))
        if im.getbbox()!=(0,0,im.width,im.height):raise ValueError('invalid cell extent')
        fixed(14+i,im,-width,-width)
    fixed(20,texture(root/'wpicture00/wpicture00_01.dds'),-27,-128)
    for i in (2,3):fixed(19+i,texture(root/f'wpicture00/wpicture00_0{i}.dds'),-7,-16)
    for i in (1,2):
        im=texture(root/f'wmirror00/wmirror00_0{i}.dds')
        fixed(22+i,im,-im.width//2,-im.height)
    hand=texture(root/'clockhand00/clockhand00.dds')
    for i in range(4):
        im=hand.crop((32*i,0,32*i+32,128))
        fixed(25+i,im,-16,-88)
    for i,prefix in enumerate(('gilotine/gilotin00','needleCeil/houtyo00/houtyo00','needleCeil/tenjo/tenjyo00')):
        for j in range(2):
            im=texture(root/f'{prefix}_0{j}.dds')
            fixed(30+2*i+j,im,-(im.width//2),-im.height)
    vertical=texture(root/'shutter/shutter0.dds')
    horizontal=texture(root/'shutter/shutter1.dds')
    fixed(36,vertical.crop((0,0,16,80)))
    fixed(37,horizontal.crop((8,16,328,48)))
    fixed(38,horizontal.crop((8,16,232,48)))
    clip(39,'search00/p_hd_search00.opd')
    # Secret room masks are wider than the standard 512px atlas row.
    # Preserve all pixels and transparent margins via the original offsets.
    walls=0
    for pack in [data,*sorted(dlc.glob('*stagepackEN/data'))]:
        for path in sorted(pack.glob('gimmick/ewall/ewall*.dds')):
            bank,slot=map(int,path.stem[5:].split('_'))
            key=1000+64*bank+2*slot
            im=texture(path)
            if im.width>960:raise ValueError('unsupported secret wall width')
            for i in range(0,im.width,480):
                fixed(key+i//480,im.crop((i,0,min(i+480,im.width),im.height)),i,0)
            walls+=1
    for src in sorted(dlc.glob('*stagepackEN/data/gimmick/opdobj/p_opdobj*.opd')):
        bank,slot=map(int,src.stem[8:].split('_'))
        actor=Prop(src)
        for action,steps in actor.actions().items():
            if steps:sprites[100+32*bank+8*slot+action]=steps
    if walls!=6:raise ValueError('incomplete hidden-room masks')
    out.mkdir(mode=0o700,parents=True,exist_ok=True)
    # The shared writer uses a 512-wide strip. Reorder by height to keep
    # tall room masks from wasting entire rows. Restore the actual keys.
    ordered=sorted(sprites,key=lambda key:max(step[1][2].height for step in sprites[key]),reverse=True)
    write(out,'devices23',{i:sprites[k] for i,k in enumerate(ordered)})
    desc=out/'devices23.txt'
    rows=[]
    for line in desc.read_text().splitlines():
        i,fields=line.split(' ',1)
        rows.append(f'{ordered[int(i)]} {fields}\n')
    # The hammer has three mip levels. Import only level zero. Its handle
    # and head share the left column, separate from rotary parts on the right.
    raw=bytearray((root/'hammer/hummer00.dds').read_bytes())
    if struct.unpack_from('<7I',raw,4)!=(124,0xa1007,1360,816,1109760,0,3) or len(raw)!=1456688:
        raise ValueError('unexpected hammer texture')
    struct.pack_into('<6I',raw,8,0x1007,1360,816,0,0,0)
    sheet=decode_blocks(bytes(raw[:128+816*1360]),816,1360,b'DXT3')
    hammer=Image.new('RGBA',(480,1360))
    hammer.paste(sheet.crop((0,0,400,1000)),(0,0))
    hammer.paste(sheet.crop((0,1000,480,1360)),(0,1000))
    if hammer.getbbox()!=(4,64,467,1347):raise ValueError('hammer bounds')
    path=out/'devices23.png'
    with Image.open(path) as base:
        rects=[list(map(int,line.split()))for line in rows]
        cuts={r[3]-1 for r in rects}
        cut=min(cuts,key=lambda c:max(c,1362+base.height-c))
        if any(y<cut<y+h for _,_,x,y,w,h,_,_ in rects):
            raise ValueError('atlas cut crossed sprite')
        atlas=Image.new('RGBA',(base.width*2,max(cut,1362+base.height-cut)))
        atlas.paste(base.crop((0,0,base.width,cut)),(0,0))
        atlas.paste(base.crop((0,cut,base.width,base.height)),(base.width,1362))
        atlas.paste(hammer,(base.width+1,1))
        rows=[]
        for r in rects:
            if r[3]>=cut:
                r[2]+=base.width
                r[3]+=1362-cut
            rows.append(' '.join(map(str,r))+'\n')
        rows.append(f'40 1 {base.width+1} 1 480 1360 -146 -96\n')
    atlas.save(path)
    desc.write_text(''.join(rows),encoding='ascii')
    print('devices23 final',atlas.size,'frames',len(rows))
if __name__=='__main__':
    os.umask(0o077)
    export(*map(Path,sys.argv[1:]))
