#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
clang++ -std=c++20 -Wall -Wextra -Werror -O1 -fsanitize=address,undefined -fno-sanitize-recover=all encounter/test.cpp base/stage.cpp topology/topology.cpp topology/floors.cpp actors/ambient.cpp boss/boss.cpp -o private/arena
STAGE=private/assets private/arena
