#!/bin/sh
set -eu
umask 077
if [ "$#" != 2 ]; then echo 'usage: raid/test.sh data DLC' >&2; exit 2; fi
dir=$(CDPATH= cd "$(dirname "$0")" && pwd)
out="$dir/private/assets"
mkdir -p "$out"
python3 -B "$dir/export.py" "$1" "$out" "$2"
python3 -B "$dir/shots.py" "$1" "$out" "$2"
python3 -B - "$out" <<'PY'
from pathlib import Path
import sys
from PIL import Image
out=Path(sys.argv[1])
with Image.open(out/'raidshot.png') as atlas:
    actions=set()
    for row in (out/'raidshot.txt').read_text().splitlines():
        i,t,u,v,w,h,x,y=map(int,row.split())
        assert t>0 and x==-(w//2) and y==-(h//2)
        assert atlas.crop((u,v,u+w,v+h)).getchannel('A').getbbox()==(0,0,w,h)
        actions.add(i)
    assert actions=={1,3,4,5,6,7,8,9,10}
PY
"${CXX:-clang++}" -DRAID23_TEST -std=c++20 -Wall -Wextra -Werror -fsanitize=address,undefined -O1 \
    "$dir/test.cpp" -o "$dir/private/check"
"$dir/private/check" "$out"
