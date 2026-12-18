"""Local-only verification of the stage audio import using its manifest."""
import argparse
import hashlib
import json
from pathlib import Path
import wave

from export_audio import convert, ffmpeg


# Independently decoded direct XSB wave references for the pinned inputs.
EXPECTED = {
    'jump.wav': ('SE_Player_Preset', 0, 400),
    'jump2.wav': ('SE_Player_Preset', 0, 630),
    'backstep.wav': ('SE_Player_Preset', 2, 300),
    'land.wav': ('SE_Player_Preset', 13, 300),
    'attack.wav': ('SE_Player_Preset', 27, 0),
    'hit.wav': ('SE_Player_Preset', 34, 0),
    'hurt.wav': ('VXJ_SOMA', 20, 0),
    'candle.wav': ('SE_Gimmik_Preset', 37, -200),
    'heart.wav': ('SE_System_Preset', 2, 100),
    'pause.wav': ('SE_System_Preset', 17, 200),
    'resume.wav': ('SE_System_Preset', 9, 0),
    'bgm.ogg': ('BGM_1_1', 0, 0),
}


def check(target):
    manifest = json.loads((target/'audio.json').read_text())
    if set(manifest) != set(EXPECTED):
        raise ValueError('Cue list mismatch')
    for name, want in EXPECTED.items():
        info = manifest[name]
        path = target/name
        raw = path.read_bytes()
        if hashlib.sha256(raw).hexdigest() != info['sha256']:
            raise ValueError('Changed file '+name)
        if tuple(info[k] for k in ('wave_bank', 'wave_index', 'pitch_cents')) != want:
            raise ValueError('Cue mismatch '+name)
        if name.endswith('.ogg'):
            if info['category_name'] != 'Stage_BGM' or info['channels'] != 2:
                raise ValueError('Expected stereo stage music')
            if info['loop_start_48k'] != 896147 or info['output_frames_48k'] != 4866533:
                raise ValueError('Unexpected loop bounds')
            pcm = convert(ffmpeg(), raw, ['-c:a', 'pcm_s16le', '-f', 's16le'])
        else:
            with wave.open(str(path), 'rb') as w:
                if (w.getnchannels(), w.getframerate(), w.getsampwidth()) != (1, 48000, 2):
                    raise ValueError('Expected mono 48k PCM16')
                pcm = w.readframes(w.getnframes())
        if len(pcm) != info['output_frames_48k']*2*info['channels']:
            raise ValueError('Truncated or padded output '+name)
        # Check peak over both channels and estimate RMS over every eighth frame.
        all_samples = memoryview(pcm).cast('h')
        samples = all_samples[::8*info['channels']]
        rms = (sum(x*x for x in samples)/len(samples))**.5
        peak = max(map(abs, all_samples))
        if not 25 < rms < peak < 32767:
            raise ValueError('Invalid amplitude '+name)
        print(name, info['category_name'], 'frames', info['output_frames_48k'],
              'peak', peak, 'rms', round(rms, 1))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('target', type=Path)
    check(parser.parse_args().target)
