#!/usr/bin/env bash
set -euo pipefail
umask 077
cd "$(dirname "$0")"
mkdir -p private tapes
export STAGE="$PWD/../private/assets"
clang++ -std=c++20 -O3 -Wall -Wextra -Werror -ffp-contract=off adapt.cpp ../base/stage.cpp ../topology/topology.cpp ../topology/floors.cpp ../actors/ambient.cpp ../boss/boss.cpp -o private/adapt
if [[ "$#" == 0 ]];then set -- 10 6 3 4 5 7 8 9;fi
private/adapt "$@"
