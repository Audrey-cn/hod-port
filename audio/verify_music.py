"""Validate the exported chapter tracks independently of the encoder path."""
from hashlib import sha256
from pathlib import Path
import sys, json, struct
from export_audio import convert, ffmpeg

STAGES=(0,1,2,5,7,8,4,3,9,10,11)
CUES=('1_1','1_2','1_3','2_3','3_2','3_3','2_2','DLC01_01','DLC01_03','DLC01_10','DLC04_01')
BOSSES=('1_B1','1_B1','1_B2','2_B2','3_B1','3_B2','2_B1','DLC01_02','DLC01_04','DLC01_11','DLC04_02')
MILLIS=(18670,36804,3832,12699,20187,9110,27426,19398,24361,3768,9512)
def check(out):
    tracks=json.loads((out/'music.json').read_text())
    assert len(tracks)==11
    if (out/'audio.json').exists():
        first=json.loads((out/'audio.json').read_text())['bgm.ogg']
        assert first['sha256']==tracks[0]['sha256']
    assert len({r['sha256'] for r in tracks})==11
    for index,r in enumerate(tracks):
        assert r['index']==index and r['stage']=='stage00_%02d'%STAGES[index]
        assert r['cue']=='BGM_'+CUES[index] and r['boss_cue']=='BGM_'+BOSSES[index]
        assert r['loop_ms']==MILLIS[index] and r['wave_bank']==r['cue']
        filename='bgm%d.ogg'%index if index else 'bgm.ogg'
        assert r['file']==filename
        raw=(out/filename).read_bytes()
        assert sha256(raw).hexdigest()==r['sha256'] and raw.startswith(b'OggS')
        p=raw.index(b'\x01vorbis')+11
        assert struct.unpack_from('<BI',raw,p)==(2,48000)
        pcm=convert(ffmpeg(),raw,['-c:a','pcm_s16le','-f','s16le'])
        frames=len(pcm)//4
        assert r['output_frames_48k']==frames
        assert r['loop_start_48k']==round(r['loop_start']*48000/r['sample_rate'])
        assert r['loop_end_48k']==round((r['loop_start']+r['loop_frames'])*48000/r['sample_rate'])
        assert 0<r['loop_start_48k']<frames
        assert 0<=r['loop_end_48k']-frames<=(160 if index==7 else 0)
        samples=memoryview(pcm).cast('h')
        levels=[round((sum(v*v for v in samples[ch::128])/len(samples[ch::128]))**0.5) for ch in (0,1)]
        assert all(25<level<21000 for level in levels)
        print(filename,r['cue'],frames,'loop ms',MILLIS[index],'end delta',frames-r['loop_end_48k'],'RMS',*levels)
if __name__=='__main__':
    check(Path(sys.argv[1]))
