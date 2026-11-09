#!/usr/bin/env bash
# P-REN-65 Skatepark canyon rims seen from below the south rim. rim_straight/: free camera at
# (125 m, -10 m, 25 m) looking at the rim at (125 m, 15 m, 48 m). rim_diagonal/: free camera at
# (30 m, -58 m, 30 m) looking at (30 m, -40 m, 49 m).
# Correct: the brown ceiling ends cleanly at the canyon wall with no gap.
# Wrong: a gap, slit or dashed dark band between the ceiling and the wall; saw teeth anywhere
# along a rim.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/map_b_skatepark_canyon_rim}"
V=bazel-bin/tools/scene_viewer/scene_viewer
"$V" \
    --out "$out/rim_straight" \
    --map skatepark \
    --camera free \
    --camera-frame world \
    --camera-at 125000,-10000,25000 \
    --look-at 125000,15000,48000 \
    --size 1280x720 \
    --at 100
"$V" \
    --out "$out/rim_diagonal" \
    --map skatepark \
    --camera free \
    --camera-frame world \
    --camera-at 30000,-58000,30000 \
    --look-at 30000,-40000,49000 \
    --size 1280x720 \
    --at 100
