#!/usr/bin/env bash
set -euo pipefail
umask 077
cd "$(dirname "$0")"
[[ "$#" == 3 ]] || { echo "usage: bash lan/guests.sh <host-private-ipv4> <six-digit-code> 4"; exit 2; }
bash mac.sh build
export STAGE="$PWD/../private/assets"
exec python3 -B guests.py "$@"
