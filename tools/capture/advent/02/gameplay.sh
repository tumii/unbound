#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Builds generated/advent/02/gameplay.mp4, the "Midair a friend" section (7.00 s, 1920x1080,
# 60 fps), in three captures joined by hard cuts (gameplay_edit.json):
# - clip A, from the drop match replay 20261202-214646-ubd_drop-client-low.ubreplay: agent 1's
#   first person through its 115.2 m midair impaler kill on agent 0 (gameplay_a.track);
# - the lead-in of clip B, from the rabbit match replay
#   20261202-203218-ubd_rabbit_hole-client-low.ubreplay: agent 1's first person up to its 46.8 m
#   shot, easing to half speed for the fire (gameplay_b_lead.track);
# - clip B itself, the ride on that disc and an orbit round the target as the disc arrives
#   (gameplay_b.track), captured at 30 fps and 30 % speed and muxed at 30 fps: one frame per
#   10 ms tick, which is what keeps the disc steady in front of the riding camera. It starts at
#   520185, half a tick after the track's first key, so no frame falls on a tick boundary.
# The section ends on a held still of the capture frame in which the disc touches the target
# (frame_000028.png of that capture).
#
# The replays are not tracked: they are read from replays/ of the main checkout, also when this
# runs in a worktree. The captures use a config directory of their own (generated/advent/02/config:
# the shipped defaults with self_view = high, so the first person shows weapon and body), and no
# HUD. Each capture opens a hidden window and needs a display. Everything is written under
# generated/advent/02/ of the checkout this runs in.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

here=tools/capture/advent/02
out=generated/advent/02
config="$out/config"
replays="$(git rev-parse --path-format=absolute --git-common-dir)/../replays"
replay_a="$replays/20261202-214646-ubd_drop-client-low.ubreplay"
replay="$replays/20261202-203218-ubd_rabbit_hole-client-low.ubreplay"

bazel build //src/unbound/app:main

mkdir -p "$config"
cp configs/default.*.cfg configs/no.hud.cfg configs/pov.hud.cfg configs/video.hud.cfg "$config/"
for file in configs/default.*.cfg; do
    kind="${file#configs/default.}"
    sed 's/^self_view = .*/self_view = high/' "$file" > "$config/player.$kind"
done

rm -rf "$out/cap_gameplay_a" "$out/cap_gameplay_b_lead" "$out/cap_gameplay_b"
./play --config-dir "$config" --replay "$replay_a" --capture "$out/cap_gameplay_a" \
    --capture-from 102070 --capture-to 104900 \
    --capture-track "$here/gameplay_a.track" --capture-hud no
./play --config-dir "$config" --replay "$replay" --capture "$out/cap_gameplay_b_lead" \
    --capture-from 515700 --capture-to 520180 \
    --capture-track "$here/gameplay_b_lead.track" --capture-hud no
./play --config-dir "$config" --replay "$replay" --capture "$out/cap_gameplay_b" \
    --capture-fps 30 --capture-from 520185 --capture-to 520485 \
    --capture-track "$here/gameplay_b.track" --capture-hud no

python3 tools/capture/mux.py "$out/cap_gameplay_a" "$out/gameplay_a.mp4"
python3 tools/capture/mux.py "$out/cap_gameplay_b_lead" "$out/gameplay_b_lead.mp4"
python3 tools/capture/mux.py "$out/cap_gameplay_b" "$out/gameplay_b.mp4" --fps 30

python3 tools/clip_edit/edit.py "$here/gameplay_edit.json" "$out/gameplay.mp4"
