#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Builds generated/advent/15/shenanigans.mp4 (about 10.4 s, 1920x1080, 60 fps) from the 12-15
# drop recording: imot grapples tumi, both sprint with their speed lances out at 400 %, and the
# rope wraps a pillar at 40 % (shenanigans.track.ubd). One capture without a HUD, cut by
# shenanigans_edit.json, which puts the speed marks on.
# The replay is read from replays/ of the main checkout; the capture needs a display. Writes
# under generated/advent/15/, the stills to its stills/.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

here=tools/capture/advent/15
out=generated/advent/15
config="$out/config"
replays="$(git rev-parse --path-format=absolute --git-common-dir)/../replays"
r_drop2="$replays/20261215-215501-ubd_drop-server-low.replay.ubd"

bazel build //src/unbound/app:main

source tools/capture/advent/config.sh
advent_config "$config"
python3 tools/capture/advent/speed_mark.py "$out/marks/x4.png" x4
python3 tools/capture/advent/speed_mark.py "$out/marks/x0.4.png" x0.4

rm -rf "$out/cap_shenanigans" "$out/shenanigans_raw.mp4" "$out/shenanigans.mp4"
./play --config-dir "$config" --replay "$r_drop2" --capture "$out/cap_shenanigans" \
    --capture-from 242800 --capture-to 266400 \
    --capture-track "$here/shenanigans.track.ubd" --capture-hud no
python3 tools/capture/mux.py "$out/cap_shenanigans" "$out/shenanigans_raw.mp4"
python3 tools/clip_edit/edit.py "$here/shenanigans_edit.json" "$out/shenanigans.mp4"

# still FRAME NAME: frame FRAME of shenanigans.mp4 to $out/stills/NAME.png.
still() { mkdir -p "$out/stills"; ffmpeg -v error -y -i "$out/shenanigans.mp4" -vf "select=eq(n\,$1)" -frames:v 1 "$out/stills/$2.png"; }
still 241 shenanigans_255600
still 450 shenanigans_264600
still 180 shenanigans_mark_x4
