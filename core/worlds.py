"""Construct the content index from base and add-on roots, never from capture files."""
from pathlib import Path
import json,sys,struct,shutil,zlib,re,concurrent.futures
import numpy as np
from PIL import Image
root=Path(__file__).resolve().parents[1]
sys.path[:0]=[str(root),str(root/'map'),str(root/'actors')]
from core.discovery import discover
from map.export_map import decode_blocks
from visibility.export import export as visibility
from actors.export_actors import write,check

def layers(blob, dims):
    w,h=dims
    check(blob[:4]==b'DDS ' and struct.unpack_from('<II',blob,12)==(h,w),'canvas dimensions')
    fmt=struct.unpack_from('<8I',blob,76)
    if fmt[1]==4 and blob[84:88]==b'DXT3':
        check(w%4==h%4==0 and len(blob)>=128+w*h,'BC2 mip')
        base=bytearray(blob[:128+w*h])
        struct.pack_into('<6I',base,8,0x1007,h,w,0,0,0)
        return decode_blocks(bytes(base),w,h,b'DXT3')
    if fmt==(32,65,0,32,0xff0000,0xff00,0xff,0xff000000):
        check(len(blob)>=128+w*h*4,'ARGB mip')
        return Image.frombytes('RGBA',(w,h),blob[128:128+w*h*4],'raw','ARGB')
    check(fmt==(32,65,0,16,31744,992,31,32768) and len(blob)>=128+2*w*h,'unsupported pixel format')
    # The local A1R5G5B5 payload contains big-endian pixel words.
    lut=np.arange(65536,dtype=np.uint32)
    table=np.zeros((65536,4),np.uint8)
    for i,b in enumerate([10,5,0]):
        c=(lut>>b)&31
        table[:,i]=(c<<3)|(c>>2)
    table[:,3]=(lut>>15)*255
    values=np.frombuffer(blob,dtype='>u2',count=w*h,offset=128).reshape(h,w)
    return Image.fromarray(table[values])

def surface(data,key,w,h):
    arc=(data/'arc'/(key+'.arc')).read_bytes()
    magic,ver,n,res,filename,off,size,count=struct.unpack_from('>8I',arc)
    check((magic,ver,n,res,filename,off)==(0x19751120,1,1,0,32,64)
        and 128<=size<=128+5*w*(h+15) and 0<count<=len(arc)-off,'bad map surface')
    check(arc[filename:off].split(b'\0')[0]==('data/stage/'+key+'.dds').encode(),'unexpected filename')
    d=zlib.decompressobj()
    raw=d.decompress(arc[off:off+count],size+1)
    check(len(raw)==size and d.eof and not d.unused_data and not d.unconsumed_tail,'bad payload')
    ih,iw=struct.unpack_from('<II',raw,12)
    # The Origins art has a ten-pixel apron below the last collision row.
    check(iw==w and h<=ih<h+16 and struct.unpack_from('<I',raw,28)[0]==2,'bad dimensions')
    im=layers(raw,(w,ih))
    return im if ih==h else im.crop((0,0,w,h))

def extract(args):
    row,data,out=args
    key,w,h=row['key'],row['width'],row['height']
    dest=out/key
    dest.mkdir(exist_ok=True,parents=True)
    for suffix in ['_hit.hit2','_set.dat','_set_hard.dat']:
        shutil.copyfile(data/'stage'/(key+suffix),out/(key+suffix))
    for name in ('bg','fg'):
        im=surface(data,key+'_'+name,w,h)
        im.save(dest/(name+'.png'),compress_level=2)
        with Image.open(dest/(name+'.png')) as back:
            check(back.size==im.size and back.tobytes()==im.tobytes(),'pixel round-trip')
        del im
    if row['far']:
        raw=(data/'stage'/(key+'_far.dds')).read_bytes()
        fh,fw=struct.unpack_from('<II',raw,12)
        decode_blocks(raw,fw,fh,b'DXT1').save(dest/'far.png',compress_level=2)
    visibility(dest)
    print('checked',key,w,h,flush=True)

def bundle(data,dlc,out,mode='all'):
    order=[data]+sorted(dlc.glob('*stagepack*/data'))
    sets={}
    wallRows=[];actions={}
    for d in order:
        for row in discover(d):
            check(row['key'] not in sets,'duplicate map')
            sets[row['key']]=(row,d,out)
        for f in sorted(d.glob('gimmick/bwall/*.dds')):
            m=re.fullmatch(r'bwall([0-9]+)_([0-9]+)\.dds',f.name)
            if m is None:continue
            bank,index=map(int,m.groups())
            ident=bank*256+index
            raw=f.read_bytes(); h,w=struct.unpack_from('<II',raw,12)
            check(ident not in actions and 0<w<=512 and 0<h<=512 and not (w%16 or h%16),'wall dimensions')
            actions[ident]=[(1,(0,0,layers(raw,(w,h))))]
            wallRows.append('{%d,%d,%d},'%(ident,w,h))
    write(out,'walls',actions)
    (out.parent/'wall.inc').write_text('\n'.join(wallRows)+'\n')
    # File suffixes are resource IDs, independent of chapter number.
    campaign=['stage00_%02d'%i for i in (0,1,2,5,7,8,4,3,9,10,11)]
    check(set(sets)==set(campaign),'different campaign revision')
    rows=[sets[key][0] for key in campaign]
    (out.parent/'worlds.json').write_text(json.dumps(rows,indent=2)+'\n')
    (out.parent/'worlds.inc').write_text(''.join(
        '{"%s",%d,%d,%d,%s,0x%sULL},\n'%(r['key'],r['width'],r['height'],r['rooms'],'true' if r['far'] else 'false',r['digest'][:16]) for r in rows))
    if mode=='index':return
    # First map keeps its original flat asset paths for legacy host tests.
    with concurrent.futures.ThreadPoolExecutor(2) as pool:
        for task in [pool.submit(extract,sets[k]) for k in campaign[1:] if mode=='all' or mode==k]:
            task.result()
if __name__=='__main__':
    bundle(*map(Path,sys.argv[1:4]),*sys.argv[4:])
