#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
umask 077
clang++ -std=c++20 -Wall -Wextra -Werror -O1 -g -fsanitize=undefined,address -fno-sanitize-recover=all \
    roster/check_dual.cpp topology/topology.cpp -o roster/private/check_dual
clang++ -std=c++20 -Wall -Wextra -Werror -O1 -g -fsanitize=undefined,address -fno-sanitize-recover=all \
    roster/check_upgrade.cpp topology/topology.cpp -o roster/private/check_upgrade
if [[ $# -ge 2 ]]; then
    python3 -B roster/check_dual.py "$@"
    python3 -B roster/check_dual_actor.py
    if [[ -f roster/private/ro.bin && -f roster/private/data26.bin ]]; then
        python3 -B roster/check_objects.py "$@"
        python3 -B roster/check_lifecycle.py "$@"
        if [[ -f private/assets/union26.txt && -f private/assets/holy26.txt ]]; then
            python3 -B roster/check_nine.py
            roster/private/check_upgrade
        fi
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
