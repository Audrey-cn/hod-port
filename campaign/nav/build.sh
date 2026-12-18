#!/bin/bash
set -eu
cd "$(dirname "$0")/../.."
mkdir -p campaign/private
clang++ -std=c++20 -O3 -Wall -Wextra -Werror campaign/nav/nav.cpp base/stage.cpp topology/topology.cpp topology/floors.cpp actors/ambient.cpp boss/boss.cpp -o campaign/private/nav
