#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# P-VIS-04 Laser tracking: the ego holds its laser on a running enemy with `aim_at`; past the warm-up
# `laser_mark` holds on agent 1 every tick, so full information and the enemy's path tube show.
# Wrong: no beam on the runner, no tube, corners only.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/vis_a_laser_track}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --map flat \
    --ego-team 1 \
    --suit medium \
    --laser \
    --agent suit=light,team=2,x=20000,y=-6000 \
    --hud default \
    --knowledge \
    --camera third \
    --size 1280x720 \
    --do "aim_at:1@0,1:move:l:2000@0" \
    --at 500,1500
