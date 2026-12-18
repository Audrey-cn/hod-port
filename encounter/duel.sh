#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")/.."
clang++ -std=c++20 -Wall -Wextra -Werror -O3 encounter/duel.cpp base/stage.cpp topology/topology.cpp topology/floors.cpp actors/ambient.cpp boss/boss.cpp -o private/duel
STAGE=private/assets private/duel
