#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Chaingun L is two clusters of four barrels side by side in one block (a pair of two 4-barrel
# chainguns in one chassis). Two ticks 20 ms apart in sustained fire (fire held from 100 ms; the
# 750 ms spin-up is over by 900 ms): at full spin the ring turns one barrel step (360/4 = 90
# degrees) per 40 ms cooldown, so the second frame shows each cluster's ring turned 45 degrees from
# the first. Correct: the barrels sit halfway between their first-frame places. Wrong: the same
# ring in both frames (no spin). First person (same framing as weapons_b) puts the
# shoulder-mounted weapon in frame, close to camera. Run `bazel build //tools/scene_viewer` first;
# this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/weapons_c_chaingun_l}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit heavy \
    --weapons sword,pistol,chaingun_s,chaingun_m,chaingun_l \
    --camera first \
    --size 1280x720 \
    --do "switch:4@0,fire_hold:1000@100" \
    --at 1000,1020
