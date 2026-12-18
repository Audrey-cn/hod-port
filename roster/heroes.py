import re
import struct

_NAME_RE = re.compile(r"^[A-Za-z0-9_]+$")
_INDEX_RE = re.compile(r"^[A-Za-z0-9_]+/[A-Za-z0-9_]+$")

_FIXED = 140
_HEADER = 4

_ID_OFF = 0
_HP_OFF = 28
_MP_OFF = 30
_STATS_OFF = 34
_STATS_COUNT = 5
_SLOTS_OFF = 44
_SLOTS_COUNT = 15
_NAME_OFF = 104
_NAME_LEN = 16
_ASSET_OFF = 120
_ASSET_LEN = 16
_GROUP_OFF = 136
_N_OFF = 137
_PAD_OFF = 138
_PAD_LEN = 2
_SKILL_OFF = 140
_SKILL_LEN = 4


def _read_cstr(buf: bytes, off: int, length: int) -> str:
    chunk = buf[off:off + length]
    if len(chunk) != length:
        raise ValueError("record truncated")
    z = chunk.find(b"\x00")
    if z == -1:
        raise ValueError("string not zero terminated")
    if any(chunk[z + 1:]):
        raise ValueError("unexpected bytes after terminator")
    raw = chunk[:z]
    try:
        s = raw.decode("ascii")
    except UnicodeDecodeError as exc:
        raise ValueError("non-ASCII characters in string") from exc
    return s


def parse_heroes(raw: bytes) -> list:
    if not isinstance(raw, (bytes, bytearray, memoryview)):
        raise ValueError("raw must be bytes")
    data = bytes(raw)
    if len(data) < _HEADER:
        raise ValueError("data too short for header")
    (count,) = struct.unpack_from(">I", data, 0)
    if count < 1 or count > 32:
        raise ValueError("count out of range")
    pos = _HEADER
    heroes = []
    seen_ids = set()
    for _ in range(count):
        if pos + _FIXED > len(data):
            raise ValueError("record header truncated")
        start = pos
        (rid,) = struct.unpack_from(">I", data, pos + _ID_OFF)
        if rid < 1 or rid > 32:
            raise ValueError("id out of range")
        if rid in seen_ids:
            raise ValueError("duplicate id")
        seen_ids.add(rid)
        hp, = struct.unpack_from(">H", data, pos + _HP_OFF)
        mp, = struct.unpack_from(">H", data, pos + _MP_OFF)
        if hp == 0:
            raise ValueError("hp must be positive")
        if mp == 0:
            raise ValueError("mp must be positive")
        stats = tuple(data[pos + _STATS_OFF + i] for i in range(_STATS_COUNT))
        slots = struct.unpack_from(">15I", data, pos + _SLOTS_OFF)
        name = _read_cstr(data, pos + _NAME_OFF, _NAME_LEN)
        if not _NAME_RE.fullmatch(name):
            raise ValueError("invalid name")
        asset = _read_cstr(data, pos + _ASSET_OFF, _ASSET_LEN)
        if not _INDEX_RE.fullmatch(asset):
            raise ValueError("invalid asset index")
        group = data[pos + _GROUP_OFF]
        n = data[pos + _N_OFF]
        pad = data[pos + _PAD_OFF:pos + _PAD_OFF + _PAD_LEN]
        if pad != b"\x00\x00":
            raise ValueError("padding bytes must be zero")
        pos += _FIXED
        end = pos + n * _SKILL_LEN
        if end > len(data):
            raise ValueError("skills section truncated")
        skills = struct.unpack_from(">%dI" % n, data, pos) if n else ()
        pos = end
        raw_record = data[start:pos]
        heroes.append({
            "id": rid,
            "name": name,
            "asset": asset,
            "hp": hp,
            "mp": mp,
            "stats": stats,
            "slots": slots,
            "group": group,
            "skills": skills,
            "raw": raw_record,
        })
    if pos != len(data):
        raise ValueError("trailing data present")
    return heroes
