import hashlib
import pathlib
import re
import struct
from typing import List, Tuple

_STAGE_NAME_RE = re.compile(r"^stage(\d{2})_(\d{2})_hit\.hit2$")
_STAGE_PREFIX_RE = re.compile(r"^stage\d{2}_\d{2}$")

_HIT2_HEADER_STRUCT = struct.Struct(">4sHHII")
_SET_HEADER_STRUCT = struct.Struct(">4s")
_SET_OFFSETS_STRUCT = struct.Struct(">5I")   # offset 4
_SET_COUNTS_STRUCT = struct.Struct(">3H")    # offset 24

_MAGIC_HIT2 = b"*HT*"
_MAGIC_SET = b"SSD*"

_REGION_RECORD_SIZE = 40
_ENEMY_RECORD_SIZE = 32
_SPAWN_RECORD_SIZE = 4

_MIN_WIDTH = 640
_MIN_HEIGHT = 360
_MAX_DIM = 8192
_MAX_PIXELS = 24_000_000

# Fixed fields inside a prop record (before the name region 6..32).
_PROP_FIXED = 32


def _read_exact(path: pathlib.Path, size: int, offset: int = 0) -> bytes:
    try:
        with path.open("rb") as fh:
            fh.seek(offset)
            data = fh.read(size)
    except OSError as exc:
        raise ValueError(f"cannot read {path}: {exc}") from exc
    if len(data) != size:
        raise ValueError(f"{path}: unexpected end of file")
    return data


def _file_size(path: pathlib.Path) -> int:
    try:
        return path.stat().st_size
    except OSError as exc:
        raise ValueError(f"cannot stat {path}: {exc}") from exc


def _parse_cstr(raw: bytes, offset: int, end: int, path: pathlib.Path, what: str) -> str:
    chunk = raw[offset:end]
    nul = chunk.find(b"\x00")
    if nul < 0:
        raise ValueError(f"{path}: {what} is not NUL terminated")
    name_bytes = chunk[:nul]
    try:
        name = name_bytes.decode("ascii")
    except UnicodeDecodeError as exc:
        raise ValueError(f"{path}: {what} is not ASCII") from exc
    return name


def _validate_hit2(path: pathlib.Path) -> Tuple[int, int, int]:
    size = _file_size(path)
    if size < _HIT2_HEADER_STRUCT.size:
        raise ValueError(f"{path}: HIT2 header too small")
    header = _read_exact(path, _HIT2_HEADER_STRUCT.size)
    magic, cols, rows, offset, rooms = _HIT2_HEADER_STRUCT.unpack(header)
    if magic != _MAGIC_HIT2:
        raise ValueError(f"{path}: bad HIT2 magic")
    if not (1 <= rooms <= 255):
        raise ValueError(f"{path}: room count out of range")
    width = cols * 16
    height = rows * 16
    if width < _MIN_WIDTH or height < _MIN_HEIGHT:
        raise ValueError(f"{path}: dimensions below minimum")
    if width > _MAX_DIM or height > _MAX_DIM:
        raise ValueError(f"{path}: dimension above maximum")
    if width * height > _MAX_PIXELS:
        raise ValueError(f"{path}: pixel count above maximum")
    if offset < 16:
        raise ValueError(f"{path}: data offset too small")
    expected = offset + cols * rows * 2
    if expected != size:
        raise ValueError(f"{path}: data size mismatch")
    return width, height, rooms


def _read_set_names(path: pathlib.Path) -> Tuple[List[str], List[str]]:
    size = _file_size(path)
    if size < 30:
        raise ValueError(f"{path}: SET header too small")
    head = _read_exact(path, 30)
    if head[:4] != _MAGIC_SET:
        raise ValueError(f"{path}: bad SET magic")
    spawn_off, area_off, enemy_off, prop_off, prop_len = _SET_OFFSETS_STRUCT.unpack_from(head, 4)
    spawn_n, area_n, enemy_n = _SET_COUNTS_STRUCT.unpack_from(head, 24)

    spawn_size = spawn_n * _SPAWN_RECORD_SIZE
    area_size = area_n * _REGION_RECORD_SIZE
    enemy_size = enemy_n * _ENEMY_RECORD_SIZE

    segments = [
        ("spawn", spawn_off, spawn_size),
        ("area", area_off, area_size),
        ("enemy", enemy_off, enemy_size),
        ("prop", prop_off, prop_len),
    ]

    # Segments must not cross each other; zero-length segments are permitted
    # anywhere. Non-empty segments are checked for containment and ordering.
    non_empty = [seg for seg in segments if seg[2] > 0]
    for name, off, length in non_empty:
        if off < 30 or off + length > size:
            raise ValueError(f"{path}: {name} segment out of bounds")
    non_empty.sort(key=lambda seg: seg[1])
    for i in range(len(non_empty) - 1):
        if non_empty[i][1] + non_empty[i][2] > non_empty[i + 1][1]:
            raise ValueError(f"{path}: segments overlap")

    actors: List[str] = []
    area_blob = _read_exact(path, area_size, area_off) if area_size else b""
    for i in range(area_n):
        base = i * _REGION_RECORD_SIZE
        actors.append(
            _parse_cstr(area_blob, base + 16, base + _REGION_RECORD_SIZE, path, "area name")
        )
    enemy_blob = _read_exact(path, enemy_size, enemy_off) if enemy_size else b""
    for i in range(enemy_n):
        base = i * _ENEMY_RECORD_SIZE
        actors.append(
            _parse_cstr(enemy_blob, base + 8, base + _ENEMY_RECORD_SIZE, path, "enemy name")
        )

    props: List[str] = []
    prop_blob = _read_exact(path, prop_len, prop_off) if prop_len else b""
    pos = 0
    while pos < prop_len:
        if prop_len - pos < 2:
            raise ValueError(f"{path}: truncated prop length field")
        raw_len = struct.unpack_from(">H", prop_blob, pos)[0]
        name_len = raw_len & 0x3FFF
        record_len = _PROP_FIXED + name_len
        if record_len > prop_len - pos:
            raise ValueError(f"{path}: prop record exceeds segment")
        base = pos
        props.append(_parse_cstr(prop_blob, base + 6, base + 32, path, "prop name"))
        pos += record_len
    return actors, props


def _hash_with_length(fh, digest, size: int) -> None:
    digest.update(struct.pack(">Q", size))
    remaining = size
    while remaining:
        chunk = fh.read(min(1 << 20, remaining))
        if not chunk:
            raise ValueError("unexpected end of file while hashing")
        digest.update(chunk)
        remaining -= len(chunk)


def _compute_digest(files: List[pathlib.Path]) -> str:
    digest = hashlib.sha256()
    for path in files:
        size = _file_size(path)
        try:
            with path.open("rb") as fh:
                _hash_with_length(fh, digest, size)
        except OSError as exc:
            raise ValueError(f"cannot read {path}: {exc}") from exc
    return digest.hexdigest()


def discover(data: pathlib.Path) -> List[dict]:
    root = pathlib.Path(data)
    stage_dir = root / "stage"
    arc_dir = root / "arc"
    if not stage_dir.is_dir():
        raise ValueError(f"missing stage directory: {stage_dir}")

    hits: List[Tuple[str, pathlib.Path]] = []
    for entry in stage_dir.iterdir():
        if not entry.is_file():
            continue
        m = _STAGE_NAME_RE.match(entry.name)
        if not m:
            continue
        hits.append((f"stage{m.group(1)}_{m.group(2)}", entry))

    if not hits:
        raise ValueError("no stage hit files discovered")

    hits.sort(key=lambda item: item[0])

    seen_prefixes = set()
    for prefix, _ in hits:
        if prefix in seen_prefixes:
            raise ValueError(f"duplicate stage prefix: {prefix}")
        seen_prefixes.add(prefix)

    results: List[dict] = []
    for prefix, hit_path in hits:
        if not _STAGE_PREFIX_RE.match(prefix):
            raise ValueError(f"unexpected stage prefix: {prefix}")
        set_path = stage_dir / f"{prefix}_set.dat"
        set_hard_path = stage_dir / f"{prefix}_set_hard.dat"
        bg_path = arc_dir / f"{prefix}_bg.arc"
        fg_path = arc_dir / f"{prefix}_fg.arc"
        far_path = stage_dir / f"{prefix}_far.dds"

        for required in (set_path, set_hard_path, bg_path, fg_path):
            if not required.is_file():
                raise ValueError(f"missing required file: {required}")

        width, height, rooms = _validate_hit2(hit_path)

        actors_a, props_a = _read_set_names(set_path)
        actors_b, props_b = _read_set_names(set_hard_path)

        actors = sorted(set(actors_a) | set(actors_b))
        props = sorted(set(props_a) | set(props_b))

        has_far = far_path.is_file()
        ordered = [hit_path, set_path, set_hard_path, bg_path, fg_path]
        if has_far:
            ordered.append(far_path)

        results.append(
            dict(
                key=prefix,
                width=width,
                height=height,
                rooms=rooms,
                far=has_far,
                actors=actors,
                props=props,
                digest=_compute_digest(ordered),
            )
        )

    return results
