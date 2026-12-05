#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# P-REN-65 Skatepark canyon rims seen from below the south rim. rim_straight/: free camera at
# (134 m, -13 m, 25 m) looking at the rim at (134 m, 12 m, 42 m). rim_diagonal/: free camera at
# (30 m, -40 m, 28 m) looking at (30 m, -22 m, 42 m). rim_border/: free camera at (230 m, 0, 24 m)
# looking east and up at the canyon's end at the east border (268 m, 0, 60 m).
# Correct: the brown ceiling ends cleanly at the canyon wall with no gap.
# Wrong: a gap, slit or dashed dark band between the ceiling and the wall; saw teeth anywhere
# along a rim.
# P-MAP-40 canyon end, rim_border/: correct: the cut faces reach the border with sky above; judge
# the short wall stub beyond the border.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/map_b_skatepark_canyon_rim}"
V=bazel-bin/tools/scene_viewer/scene_viewer
"$V" \
    --out "$out/rim_straight" \
    --map ubd_skatepark \
    --camera free \
    --camera-frame world \
    --camera-at 134000,-13000,25000 \
    --look-at 134000,12000,42000 \
    --size 1280x720 \
    --at 100
"$V" \
    --out "$out/rim_diagonal" \
    --map ubd_skatepark \
    --camera free \
    --camera-frame world \
    --camera-at 30000,-40000,28000 \
    --look-at 30000,-22000,42000 \
    --size 1280x720 \
    --at 100
"$V" \
    --out "$out/rim_border" \
    --map ubd_skatepark \
    --camera free \
    --camera-frame world \
    --camera-at 230000,0,24000 \
    --look-at 268000,0,60000 \
    --size 1280x720 \
    --at 100
