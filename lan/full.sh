#!/usr/bin/env bash
set -euo pipefail
umask 077
cd "$(dirname "$0")"
mkdir -p private
export STAGE="$PWD/../private/assets"
clang++ -std=c++20 -O3 -Wall -Wextra -Werror -ffp-contract=off room.cpp full.cpp ../base/stage.cpp ../topology/topology.cpp ../topology/floors.cpp ../actors/ambient.cpp ../boss/boss.cpp -o private/full
python3 -B full.py "$@" | tee private/full.log
