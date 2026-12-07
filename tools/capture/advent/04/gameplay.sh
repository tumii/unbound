#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Builds the three candidate "Rail a friend" sections of advent video 4, generated/advent/04/
# gameplay_long.mp4, gameplay_moving.mp4 and gameplay_arx.mp4 (1920x1080, 60 fps), from railgun
# kills of the 12-02 playtest. Each is the killer's first person up to the shot, then a fixed eye
# behind the victim looking back along the shot, slowed to quarter speed, so the beam and the hit
# read in one frame:
# - long: agent 1 on agent 2 in ubd_drop, 62.5 m gap, kill at 408870 (gameplay_long.track);
# - moving: agent 0 on agent 1 in arx_novena_ta, 44.3 m gap, both moving, kill at 513400
#   (gameplay_moving.track);
# - arx: agent 1 on agent 0 in arx_novena_ta, 58.3 m gap, kill at 256890 (gameplay_arx.track).
# The edit lists are gameplay_long_edit.json, gameplay_moving_edit.json and gameplay_arx_edit.json.
#
# The replays are not tracked: they are read from replays/ of the main checkout, also when this
# runs in a worktree. The captures use a config directory of their own (generated/advent/04/config:
# the shipped defaults with self_view = high, so the first person shows weapon and body), and a
# HUD set of their own (killfeed.hud.cfg there: the video HUD without its score and announcement
# elements, so only the event log with the kill feed is drawn). Each capture opens a hidden window
# and needs a display. Everything is written under generated/advent/04/ of the checkout this runs
# in.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

here=tools/capture/advent/04
out=generated/advent/04
config="$out/config"
replays="$(git rev-parse --path-format=absolute --git-common-dir)/../replays"
drop="$replays/20261202-212413-ubd_drop-client-low.ubreplay"
arx="$replays/20261202-202000-arx_novena_ta-client-low.ubreplay"

bazel build //src/unbound/app:main

mkdir -p "$config"
cp configs/default.*.cfg configs/no.hud.cfg configs/pov.hud.cfg configs/video.hud.cfg "$config/"
for file in configs/default.*.cfg; do
    kind="${file#configs/default.}"
    sed 's/^self_view = .*/self_view = high/' "$file" > "$config/player.$kind"
done
sed -E 's/^((hud|spectator)_element_[0-9]+ = )type=(score|announce) .*/\1/' configs/video.hud.cfg \
    > "$config/killfeed.hud.cfg"

rm -rf "$out/cap_gameplay_long" "$out/cap_gameplay_moving" "$out/cap_gameplay_arx"
./play --config-dir "$config" --replay "$drop" --capture "$out/cap_gameplay_long" \
    --capture-from 406270 --capture-to 409970 \
    --capture-track "$here/gameplay_long.track" --capture-hud killfeed
./play --config-dir "$config" --replay "$arx" --capture "$out/cap_gameplay_moving" \
    --capture-from 510800 --capture-to 514500 \
    --capture-track "$here/gameplay_moving.track" --capture-hud killfeed
./play --config-dir "$config" --replay "$arx" --capture "$out/cap_gameplay_arx" \
    --capture-from 254290 --capture-to 257990 \
    --capture-track "$here/gameplay_arx.track" --capture-hud killfeed

for s in long moving arx; do
    python3 tools/capture/mux.py "$out/cap_gameplay_$s" "$out/gameplay_${s}_raw.mp4"
    python3 tools/clip_edit/edit.py "$here/gameplay_${s}_edit.json" "$out/gameplay_$s.mp4"
done
