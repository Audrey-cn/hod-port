#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")"
mkdir -p private
clang++ -std=c++20 -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all test_devices.cpp ../base/stage.cpp ../topology/topology.cpp ../topology/floors.cpp -o private/devices
private/devices
