#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
umask 077
clang++ -std=c++20 -Wall -Wextra -Werror -O1 -g -fsanitize=undefined,address -fno-sanitize-recover=all \
    roster/check_dual.cpp topology/topology.cpp -o roster/private/check_dual
if [[ $# -ge 2 ]]; then
    python3 -B roster/check_dual.py "$@"
    python3 -B roster/check_dual_actor.py
    if [[ -f roster/private/ro.bin && -f roster/private/data26.bin ]]; then
        python3 -B roster/check_objects.py "$@"
    else
        echo "P26 object comparison skipped, missing TU2 test inputs"
    fi
    if [[ -x "${LOCAL_STAGE_READER:-../native23/roster/private/stage-test}" ]]; then
        python3 -B roster/check_globus.py "$2"
    else
        echo "Globus probe skipped, LOCAL_STAGE_READER not executable"
    fi
else
    roster/private/check_dual >/dev/null
    echo 'PASS native union casting, lifetimes and bounds for 144 ordered pairs'
fi
