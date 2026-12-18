#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
bash campaign/cc.sh accept
STAGE=private/assets campaign/private/accept
