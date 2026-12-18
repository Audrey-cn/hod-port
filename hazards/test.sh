#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")"
mkdir -p private
flags=(-std=c++20 -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all)
# Shared runtime sources are compiled once and linked into both checks.
for unit in ../base/stage.cpp ../topology/topology.cpp ../topology/floors.cpp; do
    name=$(basename "$unit" .cpp)
    clang++ "${flags[@]}" -c "$unit" -o "private/$name.o"
done
clang++ "${flags[@]}" test_devices.cpp private/stage.o private/topology.o private/floors.o -o private/devices
clang++ "${flags[@]}" test_rules.cpp private/stage.o private/topology.o private/floors.o -o private/rules
private/devices
private/rules

clang++ "${flags[@]}" test_paint.cpp private/stage.o -o private/paint
private/paint
