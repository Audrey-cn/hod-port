#!/usr/bin/env bash
set -euo pipefail
umask 077
cd "$(dirname "$0")"
mkdir -p private
export STAGE="$PWD/../private/assets"
sources=(room.cpp mac.cpp ../base/stage.cpp ../topology/topology.cpp ../topology/floors.cpp ../actors/ambient.cpp ../boss/boss.cpp)
if [[ ! -x private/lan-mac ]] || [[ -n "$(find . ../app ../core ../party ../base ../actors ../hazards ../topology ../machinery ../encounter ../boss ../chapter ../cast ../roster ../raid ../loot ../session ../sync ../private -type f \( -name '*.cpp' -o -name '*.hpp' -o -name '*.inc' -o -name '*.inl' -o -name 'mac.sh' \) -newer private/lan-mac -print -quit)" ]]; then
    clang++ -std=c++20 -O3 -Wall -Wextra -Werror -ffp-contract=off "${sources[@]}" -o "private/mac-$$"
    mv "private/mac-$$" private/lan-mac
fi
if [[ "${1:-}" == build ]]; then exit 0; fi
exec private/lan-mac "$@"
