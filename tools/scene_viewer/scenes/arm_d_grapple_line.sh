#!/usr/bin/env bash
# PLAN-arm-alternatives, playtest step 6: the grapple's dummy cast -- a single F tap (throw@200,
# a one-tick press then release: the grapple fires on release with no spin-up) at a 2m-cube box
# 10m straight ahead (--box 10000, the agent's default view_yaw-0 facing) draws a bright pink line
# from the arm's hand to the box's near face for 1s. 150ms: idle, before the tap. 220ms: line just
# cast (the tap resolves on the tick after the press -- see scene_script.cpp's k_throw). 500/900ms:
# still visible (grapple_remaining_ns counts down from 1s). 1300ms: line gone. Wrong: the line
# ending short of or past the box's face, ending in mid-air instead of on it, still visible at
# 1300ms, or gone already at 900ms. Run `bazel build //tools/scene_viewer` first; this only runs
# the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/arm_d_grapple_line}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit light \
    --arm-item grapple \
    --box 10000 \
    --camera third \
    --size 1280x720 \
    --do throw@200 \
    --at 150,220,500,900,1300
