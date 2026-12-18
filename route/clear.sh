#!/usr/bin/env bash
set -euo pipefail
umask 077
cd "$(dirname "$0")"
mkdir -p private
args=(-std=c++20 -Wall -Wextra -Werror -O3 clear.cpp ../base/stage.cpp ../topology/topology.cpp ../topology/floors.cpp ../actors/ambient.cpp ../boss/boss.cpp)
case "${1:-all}" in
    all|host) ;;
    sanitize) args+=(-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all) ;;
    *) echo "usage: $0 [all|host|sanitize]" >&2; exit 2 ;;
esac
python3 -B - <<'PY'
import os, pathlib
root = pathlib.Path(os.getenv("STAGE", "../private/assets"))
for name,stage,entry,end in [('clear','set','to_fafni','clear'),('hard','set_hard','hard_entry','hard_clear')]:
  with open("private/"+name+".input", "wb") as out:
    for source in [root/("stage00_00_"+stage+".dat"),root/"stage00_00_hit.hit2",pathlib.Path(entry+".rle")]:
        data = source.read_bytes()
        out.write(len(data).to_bytes(4, "big") + data)
    out.write(pathlib.Path(end+".rle").read_bytes())
PY
target=private/clear-host
if [[ "${1:-}" == sanitize ]]; then target=private/clear-sanitize; fi
clang++ "${args[@]}" -o "$target"
"$target" <private/clear.input | tee "$target.log"
"$target" <private/hard.input | tee "$target-hard.log"
if [[ "${1:-all}" == all ]]; then
    sdk="${ANDROID_HOME:-$HOME/Library/Android/sdk}"
    ndk="${ANDROID_NDK_HOME:-$sdk/ndk/28.2.13676358}"
    bin="${BIN:-$ndk/toolchains/llvm/prebuilt/darwin-x86_64/bin}"
    "$bin/aarch64-linux-android28-clang++" "${args[@]}" -static-libstdc++ \
        -Wl,-z,max-page-size=16384 -s -o private/clear-arm64
fi
