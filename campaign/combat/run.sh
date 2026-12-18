#!/bin/bash
set -eu
umask 077
cd "$(dirname "$0")/../.."
out=campaign/combat/private
mkdir -p "$out"
clang++ -std=c++20 -Wall -Wextra -Werror -O3 campaign/combat/solve.cpp \
    topology/topology.cpp topology/floors.cpp base/stage.cpp actors/ambient.cpp boss/boss.cpp -o "$out/solve"
exec "$out/solve" "$@"
