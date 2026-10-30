#!/usr/bin/env bash
# The chaingun L mark beyond 500 m: a heavy high over `rolling_hills_1600x1600` fires a near-level
# burst (`look:0,-3`) at the slope about 670 m ahead. Checked with `scene_trace`: the rounds reach x
# about 475 m, z about 50 m. A free world camera stands near the impact.
# Correct: marks on the slope at that range. Wrong: no mark in either shot.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/weapons_k_chaingun_l_far_mark}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --map rolling_hills_1600x1600 \
    --suit heavy \
    --weapons melee,pistol,chaingun_s,disc_launcher_m,chaingun_l \
    --spawn-xy -200000,0,90000 \
    --camera free \
    --camera-frame world \
    --camera-at 440000,-30000,80000 \
    --look-at 474000,0,50000 \
    --size 1280x720 \
    --do "look:0,-3@0,switch:4@0,fire_hold:3000@400" \
    --at 2000,3000
