#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Builds the two candidate "Lance a friend" sections of advent video 3, generated/advent/03/
# gameplay_fast.mp4 and gameplay_standing.mp4 (1920x1080, 60 fps), from the speed-lance kills of
# 20261202-212413-ubd_drop-client-low.replay.ubd. Each is the killer's first person up to the strike,
# then a fixed camera beside the victim for the lance hit at quarter speed:
# - fast: agent 0 on agent 1, 63.6 m/s closing, kill at 1283330 (gameplay_fast.track.ubd);
# - standing: agent 1 on the standing agent 2, 29.2 m/s closing, kill at 1163700
#   (gameplay_standing.track.ubd).
# The edit lists are gameplay_fast_edit.json and gameplay_standing_edit.json.
#
# The replay is not tracked: it is read from replays/ of the main checkout, also when this runs
# in a worktree. The captures use a config directory of their own (generated/advent/03/config,
# written by advent_config in tools/capture/advent/config.sh: self_view = high, so the first
# person shows weapon and body) and its HUD sets: ego for the fast capture (the player layout in
# the first person, the event log alone at the fixed eye), killfeed for the standing one (the
# event log with the kill feed only). The series uses gameplay_fast.mp4. Each capture opens a hidden window
# and needs a display. Everything is written under generated/advent/03/ of the checkout this runs
# in.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

here=tools/capture/advent/03
out=generated/advent/03
config="$out/config"
replays="$(git rev-parse --path-format=absolute --git-common-dir)/../replays"
replay="$replays/20261202-212413-ubd_drop-client-low.replay.ubd"

bazel build //src/unbound/app:main

source tools/capture/advent/config.sh
advent_config "$config"

rm -rf "$out/cap_gameplay_fast" "$out/cap_gameplay_standing"
./play --config-dir "$config" --replay "$replay" --capture "$out/cap_gameplay_fast" \
    --capture-from 1280330 --capture-to 1284330 \
    --capture-track "$here/gameplay_fast.track.ubd" --capture-hud ego
./play --config-dir "$config" --replay "$replay" --capture "$out/cap_gameplay_standing" \
    --capture-from 1160500 --capture-to 1164700 \
    --capture-track "$here/gameplay_standing.track.ubd" --capture-hud killfeed

for s in fast standing; do
    python3 tools/capture/mux.py "$out/cap_gameplay_$s" "$out/gameplay_${s}_raw.mp4"
    python3 tools/clip_edit/edit.py "$here/gameplay_${s}_edit.json" "$out/gameplay_$s.mp4"
done
