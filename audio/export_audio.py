"""Offline import of selected cues from the user's local XACT 3.0 banks.

Only supports the single-wave, single-event sounds and XMA2 mini-formats
used by these cues. Rejects ambiguous variations, additional tracks, and
unsupported wave-bank formats rather than guessing wave indices.
"""
from __future__ import annotations

import argparse
from hashlib import sha256
import io
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import wave


SFX = {
    "jump": "SE_PL_JUMP1",
    "jump2": "SE_PL_JUMP2",
    "backstep": "SE_PL_B_DASH",
    "land": "SE_PL_LANDING",
    "attack": "SE_PL_ATK_SWORD",
    "hit": "SE_HIT_SLASH",
    "hurt": "VXJ_SOM_DAM1",
    "candle": "SE_GM_SHOKUDAI_HAKAI",
    "heart": "SE_SYS_GET_HEART",
    "pause": "SE_SYS_POPUP",
    "resume": "SE_SYS_CANSEL",
    "revive": "SE_PL_REVIBE",
    "fusion": "SE_PL_WAZA_ATK",
}


def ffmpeg():
    options = (
        os.environ.get('FFMPEG'), shutil.which('ffmpeg'),
        '/Applications/MiniMax Design.app/Contents/Resources/ffmpeg/ffmpeg',
        '/Applications/OpenFilm.app/Contents/Resources/runtime/ffmpeg/ffmpeg',
    )
    for opt in options:
        if opt and os.access(opt, os.X_OK):
            return opt
    raise FileNotFoundError("Set FFMPEG to a local ffmpeg with XMA2 and Vorbis support")


def parse_cue(raw, wanted):
    if raw[:8] != b'KBDS\x00.\x00+':
        raise ValueError("Unsupported XSB")
    simple, complex_, _, _, nbank, _, _ = struct.unpack_from(">4HBHI", raw, 19)
    sc, cc, names, _, _, _, banks, _, nidx, _ = struct.unpack_from(">10I", raw, 34)
    for i in range(simple + complex_):
        pos = struct.unpack_from(">I", raw, nidx + 6 * i)[0]
        if not names <= pos < len(raw):
            raise ValueError("Bad cue name index")
        if raw[pos:raw.index(0, pos)].decode("ascii") != wanted:
            continue
        p = sc + 5 * i if i < simple else cc + 15 * (i-simple)
        flag, so = struct.unpack_from(">BI", raw, p)
        sf, category, volume, pitch, _, length = struct.unpack_from(">BHBhBH", raw, so)
        if flag not in (4, 5) or sf > 3 or so + length > len(raw):
            raise ValueError("Unsupported cue variation")
        if sf & 1:
            if raw[so+9] != 1:
                raise ValueError("Expected one clip")
            clip = so + 10
            if sf & 2:
                clip += struct.unpack_from('>H', raw, clip)[0]
            event = struct.unpack_from('>I', raw, clip+1)[0]
            if not (clip + 9 <= event <= so+length-12):
                raise ValueError("Bad clip pointer")
            if raw[event] != 1 or (struct.unpack_from('>I', raw, event+1)[0] & 31) not in (1, 4):
                raise ValueError("Expected a single play-wave event")
            ref = event + 9
        else:
            ref = so + 9
        index, bank = struct.unpack_from('>HB', raw, ref)
        if bank >= nbank:
            raise ValueError("Bad wave bank reference")
        bank_name = raw[banks+64*bank:banks+64*(bank+1)].split(b'\0')[0].decode("ascii")
        if not bank_name.replace('_', '').isalnum():
            raise ValueError("Bad wave bank name")
        return dict(cue=wanted, cue_id=i, category=category, xact_volume=volume,
                    pitch_cents=pitch, wave_bank=bank_name, wave_index=index)
    raise KeyError(wanted)


def categories(raw):
    if raw[:8] != b'FSGX\x00.\x00*':
        raise ValueError("Unsupported XGS")
    count = struct.unpack_from('>H', raw, 19)[0]
    records, _, _, _, _, _, names = struct.unpack_from('>7I', raw, 33)
    labels = raw[names:].split(b'\0', count)
    return [(labels[i].decode('ascii'), raw[records+10*i+8]) for i in range(count)]


def xma2(raw, info):
    if raw[:12] != b'DNBW\0\0\0.\0\0\0,':
        raise ValueError("Unsupported XWB")
    base, _, meta, size, _, _, _, _, data, length = struct.unpack_from(">10I", raw, 12)
    flags, count = struct.unpack_from('>II', raw, base)
    name = raw[base+8:base+72].split(b'\0')[0].decode('ascii')
    if name != info['wave_bank'] or flags & 0x20000 or size != 24*count:
        raise ValueError("Wrong bank or compact XWB")
    i = info['wave_index']
    if not 0 <= i < count:
        raise ValueError("Wave outside bank")
    duration, fmt, offset, n, loop, span = struct.unpack_from(">6I", raw, meta+24*i)
    channels, rate, samples = (fmt>>2) & 7, (fmt>>5) & 0x3ffff, duration >> 4
    if fmt & 3 != 1 or channels not in (1,2) or not 8000 <= rate <= 96000 or not samples:
        raise ValueError("Expected mono/stereo XMA2")
    if not 0 < n <= length-offset or data+length > len(raw) or loop+span > samples or n%2048:
        raise ValueError("Bad wave range")
    info.update(channels=channels, sample_rate=rate, encoded_frames=samples,
                loop_start=loop, loop_frames=span)
    # XMA2WAVEFORMATEX has 34 additional bytes after WAVEFORMATEX.
    f = struct.pack('<HHIIHHHHIIIIIIIBBH', 0x166, channels, rate,
                    round(rate*n/samples), 2*channels, 16, 34, 1,
                    3 if channels == 2 else 4, samples, 65536, 0, samples,
                    loop, span, 0, 4, (n+65535)//65536)
    payload = raw[data+offset:data+offset+n]
    info['xma_sha256'] = sha256(payload).hexdigest()
    riff = b'WAVEfmt ' + struct.pack('<I', len(f)) + f + b'data' + struct.pack('<I', n) + payload
    return b'RIFF' + struct.pack('<I', len(riff)) + riff


def convert(ff, source, args):
    return subprocess.run([ff, '-hide_banner', '-nostdin', '-loglevel', 'error', '-xerror',
                           '-i', 'pipe:0', *args, 'pipe:1'],
                          input=source, stdout=subprocess.PIPE, check=True).stdout


def export(data: Path, target: Path, music: str):
    ff = ffmpeg()
    encoders = subprocess.check_output([ff, '-hide_banner', '-encoders'])
    encoder = ['-c:a', 'libvorbis', '-q:a', '6'] if b'libvorbis' in encoders else [
        '-c:a', 'vorbis', '-strict', 'experimental', '-b:a', '224k']
    target.mkdir(mode=0o700, parents=True, exist_ok=True)
    sound = data / 'sound'
    levels = categories((sound/'DHD_Sound.xgs').read_bytes())
    manifest = {}
    if music not in {'BGM_1_1','BGM_1_2','BGM_1_3','BGM_2_1','BGM_2_2','BGM_2_3',
                     'BGM_3_1','BGM_3_2','BGM_3_3'}:
        raise ValueError("Expected a stage music bank")
    for key, cue in {**SFX, 'bgm': music}.items():
        is_music = key == 'bgm'
        bank = music if is_music else ('VXJ_SOMA' if cue.startswith('VXJ_') else 'SE_Presets')
        info = parse_cue((sound/(bank+'.xsb')).read_bytes(), cue)
        info['category_name'], info['category_volume'] = levels[info['category']]
        if is_music and info['category_name'] != 'Stage_BGM':
            raise ValueError("Expected a stage music cue")
        src = xma2((sound/(info['wave_bank']+'.xwb')).read_bytes(), info)
        # Bake the cue's base pitch into SFX. The original random variations
        # and positional voice mixing are left for the runtime.
        rate = round(info['sample_rate'] * 2.0**(info['pitch_cents']/1200))
        filters = ['volume=-3dB', 'asetrate='+str(rate), 'aresample=48000', 'asetpts=N/SR/TB']
        if is_music and info['loop_frames']:
            filters.append('atrim=end_sample='+str(round(
                (info['loop_start']+info['loop_frames'])*48000/rate)))
        args = ['-af', ','.join(filters)]
        if is_music:
            args.extend([*encoder, '-fflags', '+bitexact', '-f', 'ogg'])
        else:
            args.extend(['-c:a', 'pcm_s16le', '-f', 's16le'])
        result = convert(ff, src, args)
        if is_music:
            pcm = convert(ff, result, ['-c:a', 'pcm_s16le', '-f', 's16le'])
            dest = target / (key+'.ogg')
            info['loop_start_48k'] = round(info['loop_start']*48000/rate)
        else:
            pcm = result
            dest = target / (key+'.wav')
            buf = io.BytesIO()
            with wave.open(buf,'wb') as w:
                w.setparams((info['channels'], 2, 48000, 0, 'NONE', 'not compressed'))
                w.writeframes(pcm)
            result = buf.getvalue()
        frames = len(pcm)//(2*info['channels'])
        if frames < 512 or pcm.count(0) == len(pcm):
            raise ValueError("Empty or silent output")
        info.update(headroom_db=3, output_frames_48k=frames, sha256=sha256(result).hexdigest())
        dest.write_bytes(result)
        manifest[dest.name] = info
        print(dest.name, cue, info['wave_bank'], info['wave_index'], info['pitch_cents'],
              frames, round(frames / 48000, 4), flush=True)
    (target/'audio.json').write_text(json.dumps(manifest, indent=2)+'\n')
    return manifest


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('data', type=Path)
    parser.add_argument('target', type=Path)
    parser.add_argument('--music', default='BGM_1_1')
    o = parser.parse_args()
    export(o.data, o.target, o.music)
