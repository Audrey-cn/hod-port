#!/bin/sh
set -eu
cd "$(dirname "$0")"
export TMPDIR="$PWD/private"
clang++ -std=c++20 -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined \
    ambient.cpp test_ambient.cpp ../base/stage.cpp ../topology/topology.cpp -o private/test_ambient
./private/test_ambient ../private/assets
