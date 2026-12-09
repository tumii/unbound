#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Builds the three candidate "Rail a friend" sections of advent video 4, generated/advent/04/
# gameplay_long.mp4, gameplay_pov.mp4 and gameplay_arx.mp4 (1920x1080, 60 fps), from railgun
# kills of the 12-02 playtest. Long and arx are the killer's first person up to the shot, then a
# fixed eye behind the victim looking back along the shot, slowed to quarter speed, so the beam and
# the hit read in one frame; pov stays in the killer's first person, slowed to 15 % around the
# hit:
# - long: agent 1 on agent 2 in ubd_drop, 62.5 m gap, kill at 408870 (gameplay_long.track.ubd);
# - pov: agent 1 on agent 0 in arx_novena_ta, 58.3 m gap, kill at 256890, in agent 1's first person
#   (gameplay_pov.track.ubd);
# - arx: agent 1 on agent 0 in arx_novena_ta, 58.3 m gap, kill at 256890 (gameplay_arx.track.ubd).
# The edit lists are gameplay_long_edit.json, gameplay_pov_edit.json and gameplay_arx_edit.json.
#
# The replays are not tracked: they are read from replays/ of the main checkout, also when this
# runs in a worktree. The captures use the config directory generated/advent/04/config written by
# advent_config (tools/capture/advent/config.sh; self_view = high, so the first person shows weapon
# and body). Long and arx draw its killfeed HUD set (only the event log with the kill feed), pov
# its ego set (the player HUD of the first person). Each capture opens a hidden window
# and needs a display. Everything is written under generated/advent/04/ of the checkout this runs
# in.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

here=tools/capture/advent/04
out=generated/advent/04
config="$out/config"
replays="$(git rev-parse --path-format=absolute --git-common-dir)/../replays"
drop="$replays/20261202-212413-ubd_drop-client-low.replay.ubd"
arx="$replays/20261202-202000-arx_novena_ta-client-low.replay.ubd"

source tools/capture/advent/config.sh

bazel build //src/unbound/app:main

advent_config "$config"

rm -rf "$out/cap_gameplay_long" "$out/cap_gameplay_pov" "$out/cap_gameplay_arx"
./play --config-dir "$config" --replay "$drop" --capture "$out/cap_gameplay_long" \
    --capture-from 406270 --capture-to 409970 \
    --capture-track "$here/gameplay_long.track.ubd" --capture-hud killfeed
./play --config-dir "$config" --replay "$arx" --capture "$out/cap_gameplay_pov" \
    --capture-from 254290 --capture-to 257990 \
    --capture-track "$here/gameplay_pov.track.ubd" --capture-hud ego
./play --config-dir "$config" --replay "$arx" --capture "$out/cap_gameplay_arx" \
    --capture-from 254290 --capture-to 257990 \
    --capture-track "$here/gameplay_arx.track.ubd" --capture-hud killfeed

for s in long pov arx; do
    python3 tools/capture/mux.py "$out/cap_gameplay_$s" "$out/gameplay_${s}_raw.mp4"
    python3 tools/clip_edit/edit.py "$here/gameplay_${s}_edit.json" "$out/gameplay_$s.mp4"
done
