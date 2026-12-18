#!/usr/bin/env bash
set -euo pipefail
umask 077
data="$(cd "${1:?provide the local game-data/data directory}" && pwd)"
dlc="$(cd "${2:-$data/../../../Android/data/net.dojutsu.harmony/files/user/0000000000000000/58410A7A/00000002}" && pwd)"
cd "$(dirname "$0")"
mkdir -p private/assets actors/private
for tool in map/export_map.py actors/export_actors.py actors/export_more.py audio/export_audio.py topology/export_floors.py combat.py hud/export_hud.py party/export.py party/art.py hazards/export_props.py boss/export_boss.py loot/export_icons.py machinery/export_machinery.py;do
    python3 -B "$tool" "$data" "$PWD/private/assets"
done
python3 -B actors/ambient_data.py "$data"
cp "$data"/stage/stage00_00_{set.dat,set_hard.dat,hit.hit2} private/assets/
python3 -B visibility/export.py "$PWD/private/assets"
python3 -B core/worlds.py "$data" "$dlc" "$PWD/private/assets"
python3 -B raid/viscera.py "$data" "$PWD/private/assets"
python3 -B core/fauna.py "$data" "$PWD/private/assets" "$dlc"
python3 -B roster/export.py "$data" "$dlc"
for tool in raid/export.py raid/shots.py hazards/export_devices.py chapter/export.py cast/export.py roster/effects.py; do
    python3 -B "$tool" "$data" "$PWD/private/assets" "$dlc"
done
python3 -B audio/music.py "$data" "$PWD/private/assets" "$dlc"
python3 -B roster/names.py "$data" "$PWD/private/assets" "$dlc"
python3 -B roster/treasure.py "$data" "$dlc"
python3 -B encounter/merge.py
