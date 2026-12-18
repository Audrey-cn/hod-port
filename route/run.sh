#!/usr/bin/env bash
set -euo pipefail
umask 077
cd "$(dirname "$0")"
mkdir -p private
args=(-std=c++20 -Wall -Wextra -Werror -O3 ../base/stage.cpp ../topology/topology.cpp ../topology/floors.cpp ../actors/ambient.cpp ../boss/boss.cpp)
case "${1:-verify}" in
    search)
        clang++ "${args[@]}" plan.cpp -o private/plan
        private/plan goals.txt <start.rle >private/candidate.rle
        cmp to_fafni.rle private/candidate.rle
        ;;
    arm64)
        sdk="${ANDROID_HOME:-$HOME/Library/Android/sdk}"
        ndk="${ANDROID_NDK_HOME:-$sdk/ndk/28.2.13676358}"
        bin="${BIN:-$ndk/toolchains/llvm/prebuilt/darwin-x86_64/bin}"
        "$bin/aarch64-linux-android28-clang++" "${args[@]}" verify.cpp -static-libstdc++ \
            -Wl,-z,max-page-size=16384 -s -o private/verify-arm64
        ;;
    verify) ;;
    sanitize) args+=(-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all) ;;
    *) echo "usage: $0 [verify|search|arm64|sanitize]" >&2; exit 2 ;;
esac
clang++ "${args[@]}" verify.cpp -o private/verify
private/verify <to_fafni.rle | tee private/verified.log
if [[ "${1:-}" == arm64 ]]; then
    python3 -B - <<'BUNDLE'
import os, pathlib
root = pathlib.Path(os.getenv("STAGE", "../private/assets"))
with open("private/arm64.input", "wb") as out:
    for suffix in ["set.dat", "hit.hit2"]:
        data = (root / ("stage00_00_" + suffix)).read_bytes()
        out.write(len(data).to_bytes(4, "big") + data)
    out.write(pathlib.Path("to_fafni.rle").read_bytes())
BUNDLE
    private/verify --stream <private/arm64.input >private/stream.log
    cmp private/verified.log private/stream.log
fi
