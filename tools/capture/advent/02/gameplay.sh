#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Builds generated/advent/02/gameplay.mp4, the "Midair a friend" section (8.05 s, 1920x1080,
# 60 fps), from two match replays, in four captures joined by hard cuts (gameplay_edit.json):
# - two quick kills, each agent 1's first person through its midair disc shot on agent 0, the
#   fire, the disc's arrival and the blast:
#   - 47.0 m, from 20261202-204524-raindance_ta-client-low.replay.ubd (gameplay_q2.track.ubd);
#   - 48.3 m, from 20261202-211148-ubd_drop-client-low.replay.ubd (gameplay_q1.track.ubd);
# - the lead-in of clip B, from 20261202-211148-ubd_drop-client-low.replay.ubd: agent 1's first
#   person up to its 90.0 m disc shot, easing to half speed for the fire (gameplay_b_lead.track.ubd);
# - clip B itself, from the same replay: the ride on that disc, an orbit round agent 0 as the
#   disc arrives, and a held camera on its body and the blast (gameplay_b.track.ubd), captured at
#   30 fps and 30 % speed and muxed at 30 fps: one frame per 10 ms tick, which is what keeps the
#   disc steady in front of the riding camera. It starts at 210165, half a tick after the track's
#   first key, so no frame falls on a tick boundary. The edit list leaves out its frames 58 to 62
#   (210745 to 210785), in which the respawning agent 0 shows beside its body and the dropped
#   flag is not drawn.
#
# The replays are not tracked: they are read from replays/ of the main checkout, also when this
# runs in a worktree. The captures use a config directory of their own (generated/advent/02/config:
# the shipped defaults with self_view = high, so the first person shows weapon and body), and a
# HUD sets of their own, written by tools/capture/advent/config.sh: ego.hud.cfg, the shooter's
# own HUD (bars, weapons, crosshair, minimap, compass and the event log with the kill feed), for
# the three first-person shots, and killfeed.hud.cfg, the video HUD without its score,
# announcement, round banner and match strip elements, for the orbit clip B. Each capture opens a hidden window
# and needs a display. Everything is written under generated/advent/02/ of the checkout this runs
# in.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

here=tools/capture/advent/02
out=generated/advent/02
config="$out/config"
replays="$(git rev-parse --path-format=absolute --git-common-dir)/../replays"
replay_b="$replays/20261202-211148-ubd_drop-client-low.replay.ubd"
replay_c="$replays/20261202-204524-raindance_ta-client-low.replay.ubd"

bazel build //src/unbound/app:main

source tools/capture/advent/config.sh
advent_config "$config"

rm -rf "$out/cap_gameplay_a" "$out/gameplay_a.mp4" "$out/cap_gameplay_q1" "$out/cap_gameplay_q2" \
    "$out/cap_gameplay_q3" "$out/gameplay_q3.mp4" "$out/cap_gameplay_b_lead" "$out/cap_gameplay_b"
./play --config-dir "$config" --replay "$replay_c" --capture "$out/cap_gameplay_q2" \
    --capture-from 216390 --capture-to 218410 \
    --capture-track "$here/gameplay_q2.track.ubd" --capture-hud ego
./play --config-dir "$config" --replay "$replay_b" --capture "$out/cap_gameplay_q1" \
    --capture-from 330110 --capture-to 332120 \
    --capture-track "$here/gameplay_q1.track.ubd" --capture-hud ego
./play --config-dir "$config" --replay "$replay_b" --capture "$out/cap_gameplay_b_lead" \
    --capture-from 207700 --capture-to 210160 \
    --capture-track "$here/gameplay_b_lead.track.ubd" --capture-hud ego
./play --config-dir "$config" --replay "$replay_b" --capture "$out/cap_gameplay_b" \
    --capture-fps 30 --capture-from 210165 --capture-to 211055 \
    --capture-track "$here/gameplay_b.track.ubd" --capture-hud killfeed

python3 tools/capture/mux.py "$out/cap_gameplay_q2" "$out/gameplay_q2.mp4"
python3 tools/capture/mux.py "$out/cap_gameplay_q1" "$out/gameplay_q1.mp4"
python3 tools/capture/mux.py "$out/cap_gameplay_b_lead" "$out/gameplay_b_lead.mp4"
python3 tools/capture/mux.py "$out/cap_gameplay_b" "$out/gameplay_b.mp4" --fps 30

python3 tools/clip_edit/edit.py "$here/gameplay_edit.json" "$out/gameplay.mp4"
