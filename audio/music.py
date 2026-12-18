"""Build chapter tracks locally from the same XACT banks as export_audio.py."""
from pathlib import Path
from hashlib import sha256
from tempfile import TemporaryDirectory
from concurrent.futures import ThreadPoolExecutor
import os,sys,struct,json,re,subprocess

from export_audio import categories,parse_cue,xma2,convert,ffmpeg

# Checked in the mapped base image at offset 0x104100, six records at
# stride 0x98. Fields +0 = stage, +32 = number, +56/+88 = field/boss.
IMAGE_SHA='0d625b8143e6f25aca7fa483fbd4b649cd01bcd446bb26b78a0ee25b46e66dd8'
BASE=[
    (0,'BGM_1_1','BGM_1_B1'),(1,'BGM_1_2','BGM_1_B1'),
    (2,'BGM_1_3','BGM_1_B2'),(5,'BGM_2_3','BGM_2_B2'),
    (7,'BGM_3_2','BGM_3_B1'),(8,'BGM_3_3','BGM_3_B2'),
]
ORDER=[0,1,2,5,7,8,4,3,9,10,11]

def require(ok,text):
    if not ok:raise ValueError(text)

def cue_name(raw):
    s,sep,tail=raw.partition(b'\0')
    require(sep and not any(tail) and re.fullmatch(rb'BGM_[0-9A-Z_]+',s),'invalid cue label')
    return s.decode('ascii')

def stage_def(raw):
    require(len(raw)==152,'invalid stage record')
    index=struct.unpack_from('>I',raw,32)[0]-1
    require(6<=index<len(ORDER),'invalid chapter index')
    key=ORDER[index]
    require(raw[:16]==('stage00_%02d'%key).encode().ljust(16,b'\0') and
            raw[16:32]==('map00_%02d'%key).encode().ljust(16,b'\0'),'chapter mismatch')
    return index,key,cue_name(raw[56:88]),cue_name(raw[88:120])

def resolve(data,dlc):
    require(sha256((data.parent/'default.xex').read_bytes()).hexdigest()==IMAGE_SHA,
            'unverified base chapter table revision')
    banks={n:(i,c,b,data/'sound') for n,(i,c,b) in enumerate(BASE)}
    for p in sorted(dlc.glob('*stagepack*/data/stage/stage*_def.dat')):
        n,i,c,b=stage_def(p.read_bytes())
        require(n not in banks,'duplicate chapter')
        folder=p.parent.parent/'sound' if c.startswith('BGM_DLC') else data/'sound'
        banks[n]=(i,c,b,folder)
    require(sorted(banks)==list(range(11)),'incomplete campaign')
    return [banks[n] for n in range(11)]

def build(data,out,dlc,battle=False):
    sources=resolve(data,dlc)
    settings=categories((data/'sound/DHD_Sound.xgs').read_bytes())
    ff=ffmpeg()
    encoders=subprocess.check_output([ff,'-hide_banner','-encoders'])
    encoder=['-c:a','libvorbis','-q:a','6'] if b'libvorbis' in encoders else [
        '-c:a','vorbis','-strict','experimental','-b:a','224k']
    out.mkdir(exist_ok=True,parents=True,mode=0o700)
    original=out/'bgm.ogg'
    existing=original.is_file()
    def track(n):
        sid,cue,boss,sound=sources[n]
        name='bgm%d.ogg'%n if n else 'bgm.ogg'
        if battle:
            cue=boss
            name=cue+'.ogg'
        info=parse_cue((sound/(cue+'.xsb')).read_bytes(),cue)
        require(settings[info['category']][0]=='Stage_BGM' and info['wave_index']==0 and
                info['pitch_cents']==0 and info['wave_bank']==cue,'unexpected stage bank')
        src=xma2((sound/(cue+'.xwb')).read_bytes(),info)
        require(info['channels']==2 and info['loop_frames']>0,'expected stereo loop')
        rate=info['sample_rate']
        start=round(info['loop_start']*48000/rate)
        end=round((info['loop_start']+info['loop_frames'])*48000/rate)
        if not battle and n==0 and existing:
            if (out/'audio.json').is_file():
                current=json.loads((out/'audio.json').read_text())['bgm.ogg']
            else:
                current=json.loads((out/'music.json').read_text())[0]
            blob=original.read_bytes()
            require(current['sha256']==sha256(blob).hexdigest() and
                    current['xma_sha256']==info['xma_sha256'],'base music identity mismatch')
        else:
            filters='volume=-3dB,asetrate=%d,aresample=48000,asettb=1/48000,atrim=end_sample=%d,asetpts=N'%(rate,end)
            blob=convert(ff,src,['-af',filters,*encoder,'-fflags','+bitexact','-f','ogg'])
            (scratch/name).write_bytes(blob)
        pcm=convert(ff,blob,['-c:a','pcm_s16le','-f','s16le'])
        # The supplied eighth XMA bank decodes 144 source frames short of
        # its declared loop end. Preserve the available audio without padding.
        short=end-len(pcm)//4
        require((short==0 or ((battle or n==7) and 0<short<=2048)) and len(pcm)%4==0 and any(pcm),'unexpected decoded duration or silence '+cue+' '+str(len(pcm)//4)+' vs '+str(end))
        info.update(stage='stage00_%02d'%sid,index=n,file=name,boss_cue=boss,
                    loop_start_48k=start,loop_end_48k=end,output_frames_48k=len(pcm)//4,loop_ms=round(info['loop_start']*1000/rate),
                    sha256=sha256(blob).hexdigest())
        return info
    with TemporaryDirectory(dir=out.parent,prefix='.music-') as tmp:
        scratch=Path(tmp)
        with ThreadPoolExecutor(max_workers=2) as pool:
            if battle:
                keys=[b for _,_,b,_ in sources]
                first={key:keys.index(key) for key in keys}
                decoded={r['cue']:r for r in pool.map(track,first.values())}
                rows=[dict(decoded[cue],stage='stage00_%02d'%ORDER[i],index=i) for i,cue in enumerate(keys)]
            else:
                rows=list(pool.map(track,range(11)))
        (scratch/'music.json').write_text(json.dumps(rows,indent=2)+'\n')
        for row in rows:
            name=row['file']
            if battle:
                if (scratch/name).is_file():os.replace(scratch/name,out/name)
            elif row['index'] or not existing:os.replace(scratch/name,out/name)
            print(name,row['stage'],row['cue'],'loop',row['loop_start_48k'],row['loop_end_48k'],row['loop_ms'],'ms')
        os.replace(scratch/'music.json',out/('battle.json' if battle else 'music.json'))
    return rows

if __name__=='__main__':
    os.umask(0o077)
    args=list(map(Path,sys.argv[1:4]))
    if '--battle' not in sys.argv:build(*args)
    build(*args,battle=True)
