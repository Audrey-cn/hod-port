#!/bin/sh
set -eu
umask 077
cd "$(dirname "$0")/.."
scratch=$(mktemp -d "${TMPDIR:-/tmp}/shared23.XXXXXX")
trap 'rm -f "$scratch/test" && rmdir "$scratch"' EXIT
"${CXX:-clang++}" -std=c++20 -Wall -Wextra -Werror -O1 -fno-omit-frame-pointer \
    -fsanitize=address,undefined -fno-sanitize-recover=all \
    encounter/test_shared.cpp -o "$scratch/test"
"$scratch/test"
