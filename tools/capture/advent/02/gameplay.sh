#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Builds generated/advent/02/gameplay.mp4, the "Midair a friend" section (7.00 s, 1920x1080,
# 60 fps), from the rabbit match replay 20261202-203218-ubd_rabbit_hole-client-low.ubreplay:
# clip A is agent 0's first person through its 41.6 m midair (gameplay_a.track), clip B is agent
# 1's first person slowing to 25 % into its 46.8 m midair, riding the disc and ending in an orbit
# round the target as the disc hits (gameplay_b.track). gameplay_edit.json joins them by a hard
# cut; clip B's 4900 ms come from the track's speed keys, clip A fills the rest of the 7000 ms.
#
# The replay is not tracked: it is read from replays/ of the main checkout, also when this runs
# in a worktree. The captures use a config directory of their own (generated/advent/02/config:
# the shipped defaults with self_view = high, so the first person shows weapon and body), and no
# HUD. Each capture opens a hidden window and needs a display.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

here=tools/capture/advent/02
out=generated/advent/02
config="$out/config"
replay="$(git rev-parse --path-format=absolute --git-common-dir)/../replays/20261202-203218-ubd_rabbit_hole-client-low.ubreplay"

bazel build //src/unbound/app:main

mkdir -p "$config"
cp configs/default.*.cfg configs/no.hud.cfg configs/pov.hud.cfg configs/video.hud.cfg "$config/"
for file in configs/default.*.cfg; do
    kind="${file#configs/default.}"
    sed 's/^self_view = .*/self_view = high/' "$file" > "$config/player.$kind"
done

rm -rf "$out/cap_gameplay_a" "$out/cap_gameplay_b"
./play --config-dir "$config" --replay "$replay" --capture "$out/cap_gameplay_a" \
    --capture-from 503420 --capture-to 506000 \
    --capture-track "$here/gameplay_a.track" --capture-hud no
./play --config-dir "$config" --replay "$replay" --capture "$out/cap_gameplay_b" \
    --capture-from 518900 --capture-to 521000 \
    --capture-track "$here/gameplay_b.track" --capture-hud no

python3 tools/capture/mux.py "$out/cap_gameplay_a" "$out/gameplay_a.mp4"
python3 tools/capture/mux.py "$out/cap_gameplay_b" "$out/gameplay_b.mp4"

python3 tools/clip_edit/edit.py "$here/gameplay_edit.json" "$out/gameplay.mp4"
