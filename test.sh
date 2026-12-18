#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
clang++ -std=c++20 -Wall -Wextra -Werror -O1 -g -fsanitize=undefined,address verify.cpp base/stage.cpp topology/topology.cpp topology/floors.cpp actors/ambient.cpp boss/boss.cpp -o private/verify
./private/verify
