#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Two hover mines side by side are out of phase. hoverMinePose's own per-id phase offset (id *
# 0x9E3779B97F4A7C15 mod period) means two mines settled at the same moment must NOT show the same
# horizontal-tilt/vertical-spin angles -- each reads as its own object, not a synchronized pair. Two
# agents (heavy, team 1) 4m apart on the x axis (`x=-4000` for the second, the ego itself at the
# default x=0) each throw their own mine:shock hover mine dead ahead
# (`0:throw_hold:600@0,1:throw_hold:600@0`, the SAME release timing for both, so both spawn/settle
# at the SAME sim time -- any pose difference between them is the per-id phase, not a timing offset)
# -- they land roughly 4m apart from each other too (each ~2.6m ahead of its own thrower), both
# inside a `--distance 9000` side view. --at 2330,2500,4650,5230: the first two are well after both
# mines have settled (this scenario's own earlier scripts measure ~1600ms settle for one such throw)
# -- 170ms apart (comfortably inside both the 1200ms yaw and 2000ms pitch periods) so the pair's own
# relative phase should visibly shift between the two shots without either mine's figure jumping;
# the last two reuse hover_mine_c_alert.sh's own arm-flash (4650, red) / post-flash-blink-off (5230)
# timing -- both mines settle and arm at the same time (identical throws), so both should show the
# SAME arm/alert colour cue at the SAME shot, while their own disc angles stay out of phase. camera
# side, distance 9000 (wide enough to keep both agents and both mines in one frame). Wrong: the two
# mines' horizontal/vertical discs reading at identical angles at any shot (the phase offset not
# taking effect); either mine's arm-flash/alert-blink colour disagreeing with the other's at the
# last two shots (they are NOT meant to be out of phase -- only the discs' own spin is). Run `bazel
# build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/hover_mine_d_two_side_by_side}"
V=bazel-bin/tools/scene_viewer/scene_viewer

"$V" \
    --out "$out" \
    --map flat \
    --suit heavy --ego-team 1 \
    --grenade mine:shock \
    --agent "suit=heavy,team=1,x=-4000,grenade=mine:shock" \
    --camera side \
    --distance 9000 \
    --size 1280x720 \
    --do "0:throw_hold:600@0,1:throw_hold:600@0" \
    --at 2330,2500,4650,5230
