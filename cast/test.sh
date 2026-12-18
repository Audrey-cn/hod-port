#!/bin/sh
set -eu
umask 077
case $# in
  1|2) ;;
  *) echo "usage: cast/test.sh data [DLC]" >&2; exit 2 ;;
esac
dir=$(CDPATH= cd "$(dirname "$0")" && pwd)
mkdir -p "$dir/private"
python3 -B "$dir/test.py"
if [ "$#" = 2 ]; then
    python3 -B "$dir/export.py" "$1" "$dir/private/assets" "$2"
else
    python3 -B "$dir/export.py" "$1" "$dir/private/assets"
fi
"${CXX:-clang++}" -DCAST22_ISOLATED_TEST -std=c++20 -Wall -Wextra -Werror \
    -fsanitize=address,undefined -O1 "$dir/test.cpp" -o "$dir/private/test"
"$dir/private/test" "$dir/private/assets"
