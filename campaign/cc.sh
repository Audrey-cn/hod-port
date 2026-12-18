#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
mkdir -p campaign/private
clang++ -std=c++20 -ffp-contract=off -O3 -Wall -Wextra -Werror "campaign/$1.cpp" topology/topology.cpp topology/floors.cpp base/stage.cpp actors/ambient.cpp boss/boss.cpp -o "campaign/private/$1"
