#!/usr/bin/env bash
# The half-pipe: a medium suit skis along the straight course pipe at y = 200 m on `--map skatepark`
# (pipe from x = -80 m to 80 m, radius 6 m, axis at z = 20 m, so its bottom is at z = 14 m), seen from
# a free camera above the rim. Checked with `scene_trace`: the suit rides the bottom at about 19 m/s.
# Correct: the pipe's section reads as a half circle with the suit on its floor. Wrong: the suit
# inside the pipe wall, or a sky frame (camera outside the map).
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/ski_board_d_half_pipe}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --map skatepark \
    --suit medium \
    --spawn-xy -60000,200000,14500 \
    --camera free \
    --camera-at -7000,3000,5000 \
    --look-at 0,0,1000 \
    --size 1280x720 \
    --do "ski:3000@0,move:f:1500@0,jet:1500@0" \
    --at 1000,2000,3000
