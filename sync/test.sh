#!/usr/bin/env bash
set -euo pipefail
umask 077
cd "$(dirname "$0")"
mkdir -p private
build_and_run() {
    local target="private/sync-$1"
    shift
    "${CXX:-clang++}" -std=c++20 -Wall -Wextra -Werror "$@" test.cpp ../base/stage.cpp \
        ../topology/topology.cpp ../topology/floors.cpp ../actors/ambient.cpp ../boss/boss.cpp -o "$target"
    "$target" | tee "$target.log"
}
mode="${1:-run}"
case "$mode" in
    all|run|strict|sanitize) ;;
    *) echo "usage: $0 [run|strict|sanitize|all]" >&2; exit 2 ;;
esac
if [[ "$mode" == run || "$mode" == all ]]; then
    build_and_run test -O3
fi
if [[ "$mode" == strict || "$mode" == all ]]; then
    build_and_run strict -O3 -ffp-model=strict
fi
if [[ "$mode" == sanitize || "$mode" == all ]]; then
    build_and_run sanitize -O1 -ffp-model=strict -g -fsanitize=address,undefined -fno-sanitize-recover=all
fi
if [[ "$mode" == all ]]; then
    cmp private/sync-strict.log private/sync-sanitize.log
    echo "strict optimized vs sanitized: identical"
fi
