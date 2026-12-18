#!/usr/bin/env bash
set -euo pipefail
umask 077
cd "$(dirname "$0")"
mkdir -p private
export STAGE="$PWD/../private/assets"
clang++ -std=c++20 -O2 -Wall -Wextra -Werror -ffp-contract=off -fsanitize=address,undefined -fno-sanitize-recover=all test_locks.cpp ../base/stage.cpp ../topology/topology.cpp ../topology/floors.cpp ../actors/ambient.cpp ../boss/boss.cpp -o private/test_locks
private/test_locks | tee private/locks.log
