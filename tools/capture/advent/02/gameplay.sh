#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Builds generated/advent/02/gameplay.mp4, the "Midair a friend" section (9.75 s, 1920x1080,
# 60 fps), from three match replays, in five captures joined by hard cuts (gameplay_edit.json):
# - three quick kills, each the shooter's first person through its midair disc shot and
#   then a fixed camera beside the hit for the disc's arrival and the blast:
#   - 26 m, agent 0 on agent 1, from 20261202-212413-ubd_drop-client-low.ubreplay
#     (gameplay_q3.track);
#   - 47.0 m, agent 1 on agent 0, from 20261202-204524-raindance_ta-client-low.ubreplay
#     (gameplay_q2.track);
#   - 48.3 m, agent 1 on agent 0, from 20261202-211148-ubd_drop-client-low.ubreplay
#     (gameplay_q1.track);
# - the lead-in of clip B, from 20261202-211148-ubd_drop-client-low.ubreplay: agent 1's first
#   person up to its 90.0 m disc shot, easing to half speed for the fire (gameplay_b_lead.track);
# - clip B itself, from the same replay: the ride on that disc, an orbit round agent 0 as the
#   disc arrives, and a held camera on its body and the blast (gameplay_b.track), captured at
#   30 fps and 30 % speed and muxed at 30 fps: one frame per 10 ms tick, which is what keeps the
#   disc steady in front of the riding camera. It starts at 210165, half a tick after the track's
#   first key, so no frame falls on a tick boundary. The edit list leaves out its frames 58 to 62
#   (210745 to 210785), in which the respawning agent 0 shows beside its body and the dropped
#   flag is not drawn.
#
# The replays are not tracked: they are read from replays/ of the main checkout, also when this
# runs in a worktree. The captures use a config directory of their own (generated/advent/02/config:
# the shipped defaults with self_view = high, so the first person shows weapon and body), and a
# HUD set of their own (killfeed.hud.cfg there: the video HUD without its score and announcement
# elements, so only the event log with the kill feed is drawn). Each capture opens a hidden window
# and needs a display. Everything is written under generated/advent/02/ of the checkout this runs
# in.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

here=tools/capture/advent/02
out=generated/advent/02
config="$out/config"
replays="$(git rev-parse --path-format=absolute --git-common-dir)/../replays"
replay_a="$replays/20261202-212413-ubd_drop-client-low.ubreplay"
replay_b="$replays/20261202-211148-ubd_drop-client-low.ubreplay"
replay_c="$replays/20261202-204524-raindance_ta-client-low.ubreplay"

bazel build //src/unbound/app:main

mkdir -p "$config"
cp configs/default.*.cfg configs/no.hud.cfg configs/pov.hud.cfg configs/video.hud.cfg "$config/"
for file in configs/default.*.cfg; do
    kind="${file#configs/default.}"
    sed 's/^self_view = .*/self_view = high/' "$file" > "$config/player.$kind"
done
sed -E 's/^((hud|spectator)_element_[0-9]+ = )type=(score|announce) .*/\1/' configs/video.hud.cfg \
    > "$config/killfeed.hud.cfg"

rm -rf "$out/cap_gameplay_a" "$out/gameplay_a.mp4" "$out/cap_gameplay_q1" "$out/cap_gameplay_q2" \
    "$out/cap_gameplay_q3" "$out/cap_gameplay_b_lead" "$out/cap_gameplay_b"
./play --config-dir "$config" --replay "$replay_a" --capture "$out/cap_gameplay_q3" \
    --capture-from 449710 --capture-to 451610 \
    --capture-track "$here/gameplay_q3.track" --capture-hud killfeed
./play --config-dir "$config" --replay "$replay_c" --capture "$out/cap_gameplay_q2" \
    --capture-from 216390 --capture-to 218410 \
    --capture-track "$here/gameplay_q2.track" --capture-hud killfeed
./play --config-dir "$config" --replay "$replay_b" --capture "$out/cap_gameplay_q1" \
    --capture-from 330110 --capture-to 332120 \
    --capture-track "$here/gameplay_q1.track" --capture-hud killfeed
./play --config-dir "$config" --replay "$replay_b" --capture "$out/cap_gameplay_b_lead" \
    --capture-from 207700 --capture-to 210160 \
    --capture-track "$here/gameplay_b_lead.track" --capture-hud killfeed
./play --config-dir "$config" --replay "$replay_b" --capture "$out/cap_gameplay_b" \
    --capture-fps 30 --capture-from 210165 --capture-to 211055 \
    --capture-track "$here/gameplay_b.track" --capture-hud killfeed

python3 tools/capture/mux.py "$out/cap_gameplay_q3" "$out/gameplay_q3.mp4"
python3 tools/capture/mux.py "$out/cap_gameplay_q2" "$out/gameplay_q2.mp4"
python3 tools/capture/mux.py "$out/cap_gameplay_q1" "$out/gameplay_q1.mp4"
python3 tools/capture/mux.py "$out/cap_gameplay_b_lead" "$out/gameplay_b_lead.mp4"
python3 tools/capture/mux.py "$out/cap_gameplay_b" "$out/gameplay_b.mp4" --fps 30

python3 tools/clip_edit/edit.py "$here/gameplay_edit.json" "$out/gameplay.mp4"
