#!/usr/bin/env bash
set -euo pipefail
umask 077
cd "$(dirname "$0")"
mkdir -p private
export STAGE="$PWD/../private/assets"
sources=(room.cpp probe.cpp ../base/stage.cpp ../topology/topology.cpp ../topology/floors.cpp ../actors/ambient.cpp ../boss/boss.cpp)
flags=(-std=c++20 -Wall -Wextra -Werror -ffp-contract=off)
if [[ "${1:-}" != run ]]; then
  clang++ "${flags[@]}" -O2 -fsanitize=address,undefined -fno-sanitize-recover=all "${sources[@]}" -o private/probe
  clang++ "${flags[@]}" -O3 -DLAN24_FRAGMENT "${sources[@]}" -o private/chunked
  ndk="${ANDROID_NDK_HOME:-$HOME/Library/Android/sdk/ndk/28.2.13676358}"
  "$ndk/toolchains/llvm/prebuilt/darwin-x86_64/bin/aarch64-linux-android28-clang++" "${flags[@]}" -O3 -static-libstdc++ -Wl,-z,max-page-size=16384 -Wl,--no-undefined -s "${sources[@]}" -o private/probe-arm64
  file private/probe-arm64
fi
python3 -B check.py | tee private/results.txt
