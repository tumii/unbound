#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# ISSUE 26-09-07-09 Chaingun barrels one flat colour; spin check unfalsifiable
# Chaingun L is two clusters of four barrels side by side in one block (a pair of two 4-barrel
# chainguns in one chassis); two ticks 40ms apart (well past the 150ms slot-switch animation, one
# fire_cooldown into sustained fire) show each cluster's ring rotated by a full step (360/4 = 90
# degrees). The ticks lie after the slot switch and the first shot (earlier ticks would show
# byte-identical frames). First person (same framing as weapons_b) puts the shoulder-mounted weapon
# in frame, close to camera. Run `bazel build //tools/scene_viewer` first; this only runs the
# already-built binary.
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
    --at 700,740
