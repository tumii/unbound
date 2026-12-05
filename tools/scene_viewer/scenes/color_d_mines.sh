#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# A settled mine's body stays dark brown (plus its red arm-flash/alert-blink), with a small
# payload-coloured core -- explosive red, kinetic orange, shock cyan. The ego (heavy, team 1) and
# two teammates each place a ground mine of a different payload (throw_hold:600@0, past the arm's
# own spinup) directly ahead of themselves. side, distance 8000: a level, roughly eye-height framing
# of all three mines. top, distance 5000 (`--camera back` would look past the placing agents' own
# bodies and show no mines at all -- side plus this top-down variant both keep every mine in frame).
# --at 1000,3700: 1000ms, freshly placed and still arming (mine_armed false, no red flash yet, but
# the payload core already reads); 3700ms, armed (k_mine_arm_delay_ns is 3000ms after placement) so
# a brief red flash/any live alert blink may also be on screen, on top of the same payload core.
# Wrong: every mine's core reading the same colour regardless of payload; the core changing colour
# during the arm flash/alert blink (only the body may do that); no mine visible in a frame. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/color_d_mines}"
V=bazel-bin/tools/scene_viewer/scene_viewer

for cs in "side 1280x720 8000" "top 1920x1080 5000"; do
    set -- $cs
    "$V" \
        --out "$out/$1" \
        --map flat \
        --suit heavy --ego-team 1 \
        --grenade ground_mine:explosive \
        --agent "suit=light,team=1,x=-3000,grenade=ground_mine:impulse" \
        --agent "suit=light,team=1,x=3000,grenade=ground_mine:shock" \
        --camera "$1" \
        --distance "$3" \
        --size "$2" \
        --do "0:throw_hold:600@0,1:throw_hold:600@0,2:throw_hold:600@0" \
        --at 1000,3700
done
