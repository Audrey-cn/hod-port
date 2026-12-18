#!/usr/bin/env bash
set -euo pipefail
umask 077
cd "$(dirname "$0")"
args=(-std=c++20 -O3 -Wall -Wextra -Werror replay.cpp base/stage.cpp topology/topology.cpp topology/floors.cpp actors/ambient.cpp boss/boss.cpp)
clang++ "${args[@]}" -o private/replay-host
"$BIN/aarch64-linux-android28-clang++" "${args[@]}" -static-libstdc++ -Wl,-z,max-page-size=16384 -s -o private/replay-arm64
python3 -B - <<'PY'
from pathlib import Path
with open('private/replay.input','wb') as fp:
    for name in ['set.dat','hit.hit2']:
        b=Path('private/assets/stage00_00_'+name).read_bytes()
        fp.write(len(b).to_bytes(4,'big')+b)
PY
private/replay-host <private/replay.input >private/replay.mac
grep '^room' private/replay.mac
