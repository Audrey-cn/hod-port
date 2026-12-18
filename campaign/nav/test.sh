#!/bin/bash
set -euo pipefail
umask 077
cd "$(dirname "$0")/../.."
mkdir -p campaign/nav/private
out=campaign/nav/private
clang++ -std=c++20 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all \
    campaign/nav/check.cpp base/stage.cpp topology/topology.cpp topology/floors.cpp actors/ambient.cpp boss/boss.cpp -o "$out/check"
"$out/check"
python3 -B campaign/nav/windows.py "${1:?game-data/data}" "${2:?DLC directory}" "$PWD/$out/check"
