#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")"
mkdir -p private
clang++ -std=c++20 -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all tests.cpp ../base/stage.cpp ../topology/topology.cpp ../topology/floors.cpp ../actors/ambient.cpp ../boss/boss.cpp -o private/tests
private/tests
clang++ -std=c++20 -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all test_drops.cpp ../base/stage.cpp ../topology/topology.cpp -o private/test_drops
private/test_drops
