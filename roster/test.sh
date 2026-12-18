#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
umask 077
mkdir -p private
if [[ $# -gt 0 ]]; then
    python3 -B check.py "$@"
fi
clang++ -std=c++20 -Wall -Wextra -Werror -O1 -g -fsanitize=undefined,address -fno-sanitize-recover=all check.cpp -o private/check
private/check
if [[ $# -eq 2 ]]; then
    python3 -B check_fx.py "$@"
fi
clang++ -std=c++20 -Wall -Wextra -Werror -O1 -g -fsanitize=undefined,address -fno-sanitize-recover=all check_spells.cpp ../topology/topology.cpp -o private/check_spells
private/check_spells
clang++ -std=c++20 -Wall -Wextra -Werror -O1 -g -fsanitize=undefined,address -fno-sanitize-recover=all check_upgrade.cpp ../topology/topology.cpp -o private/check_upgrade
private/check_upgrade
