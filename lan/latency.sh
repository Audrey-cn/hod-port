#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p private
export STAGE="$PWD/../private/assets"
opts=(-std=c++20 -O3 -Wall -Wextra -Werror -ffp-contract=off room.cpp latency.cpp ../base/stage.cpp ../topology/topology.cpp ../topology/floors.cpp ../actors/ambient.cpp ../boss/boss.cpp)
clang++ "${opts[@]}" -DHOD_SERIAL_GUEST -o private/serial &
pid=$!
clang++ "${opts[@]}" -o private/pipeline
wait "$pid"
python3 -B latency.py
