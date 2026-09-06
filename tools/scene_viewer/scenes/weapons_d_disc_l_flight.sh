#!/usr/bin/env bash
# PLAN-visual-fidelity-weapons-arm, playtest step 4: the round in flight is a flat disc, 160mm
# radius. Top-down so the disc reads as a full circle. Round-2 art-critic finding: `--at` only
# fires a screenshot on an exact 10ms tick boundary (scene_viewer.cpp steps at 100 Hz and matches
# shots_ms by exact equality) -- 115 was silently dropped, and even the valid 130/150 ticks (30/
# 50ms after the fire@100 action) had the disc already outside the top camera's ground footprint
# at this distance (disc_launcher_l's muzzle speed is ~139mm/ms, so 30-50ms out is already 4-7m
# from the character). This uses 0ms and 20ms after firing (0m and ~2.8m out) instead. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/weapons_d_disc_l_flight}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit heavy \
    --weapons melee,pistol,disc_launcher_s,disc_launcher_m,disc_launcher_l \
    --camera top \
    --distance 3000 \
    --size 1280x720 \
    --do "switch:4@0,fire@100" \
    --at 100,120
