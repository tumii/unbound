#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# A settled steered lock on a flat wall: `--structure box` gives an 80 m wall 10 m tall on `--map
# flat`. A medium suit, viewing along +y with the wall on its right, jets along the wall, levels
# out, then holds the right key, toward the wall, for 1 s. Checked with `scene_trace` (the same
# arguments plus `--out /dev/null --trace -`): ski_locked at all three shots, z about 2.2 m at
# 2000 ms, then 6.8 m at 2800 ms and 8.5 m at 3000 ms with the climb's vz/vy near the full tilt.
# Correct: at 2000 ms the leaned board level; at 2800 and 3000 ms the same board turned within the
# wall, its long axis along the climb and parallel to the wall, one even gap tip to tip, feet at the
# ellipse centre. Wrong: any chord of the disc cut by the wall, or a tip standing off it.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/ski_board_f_lock_tilt}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --map flat \
    --suit medium \
    --structure box:1700,0,5000,1000,40000,5000 \
    --spawn-xy 300,-35000,4000 \
    --camera free \
    --camera-at -6000,-2000,2000 \
    --look-at 0,1000,1000 \
    --size 1280x720 \
    --do "look:90,0@0,ski:6000@0,attach:6000@0,move:f:1500@0,jet:1500@0,move:r:1000@2000" \
    --at 2000,2800,3000
