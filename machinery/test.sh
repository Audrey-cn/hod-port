#!/usr/bin/env bash
set -euo pipefail
umask 077
cd "$(dirname "$0")"
mkdir -p private
clang++ -std=c++20 -Wall -Wextra -Werror -O1 -g -fsanitize=undefined,address \
    test.cpp ../base/stage.cpp ../topology/topology.cpp -o private/test
private/test
