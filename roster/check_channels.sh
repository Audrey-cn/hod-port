#!/usr/bin/env bash
set -euo pipefail
umask 077
cd "$(dirname "$0")/.."
mkdir -p roster/private
python3 -B roster/check_channels.py "$1" "$2"
clang++ -std=c++20 -ffp-contract=off -O2 -Wall -Wextra -Werror \
    roster/check_party.cpp topology/topology.cpp topology/floors.cpp base/stage.cpp \
    actors/ambient.cpp boss/boss.cpp -o roster/private/check_party
STAGE=private/assets roster/private/check_party
