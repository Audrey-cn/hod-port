#!/bin/bash
# Rebuild the chapter 3 ascent from the exact combat replay. These are
# navigation goals for the button search. They never move the actor directly.
set -eu
umask 077
cd "$(dirname "$0")/../.."
out=campaign/combat/private
nav=campaign/private/nav
src="$out/s2.dead.rle"
seek() {
    "$nav" 2 "$@" < "$src" > "$out/upper.next"
    src="$out/upper.full.rle"
    mv "$out/upper.next" "$src"
}
seek 690 880 30 4
seek 390 430 62 16
seek 1984 570 28 14
seek 1920 1056 18 0
"$out/solve" --repath 2
