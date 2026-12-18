#!/usr/bin/env bash
set -euo pipefail
umask 077
cd "$(dirname "$0")"
clang++ -std=c++20 -Wall -Wextra -Werror -O1 -g -fsanitize=undefined,address \
    test_boss.cpp boss.cpp ../base/stage.cpp ../topology/topology.cpp -o private/test_boss
private/test_boss "${1:-../private/assets}"
