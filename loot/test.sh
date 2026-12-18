#!/bin/sh
set -eu
cd "$(dirname "$0")"
umask 077
mkdir -p private
export TMPDIR="$PWD/private"
clang++ -std=c++20 -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer \
  -fsanitize=address,undefined test.cpp ../base/stage.cpp -o private/loot-test
./private/loot-test ../private/assets/stage00_00_set.dat
