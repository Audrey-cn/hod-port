#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p party/private
export STAGE="$PWD/private/assets"
clang++ -std=c++20 -Wall -Wextra -Werror -ffp-contract=off -O1 -fsanitize=address,undefined -fno-sanitize-recover=all party/check.cpp lan/room.cpp base/stage.cpp topology/topology.cpp topology/floors.cpp actors/ambient.cpp boss/boss.cpp -o party/private/check
python3 -B party/run.py
