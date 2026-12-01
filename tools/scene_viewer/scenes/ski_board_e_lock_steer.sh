#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Steering a ski lock on the straight half-pipe of `--map ubd_skatepark` (see ski_board_d_half_pipe.sh):
# a medium suit, viewing along +x with the wall at +y, jets onto the wall and locks; the right key
# then steers away from the wall, down off the lock and across the pipe floor. Checked with
# `scene_trace` (the same arguments plus `--out /dev/null --trace -`): z is about 19.3 m at 3000 ms,
# 15.4 m at 4000 ms, 14.0 m at 4500 ms on the floor, 14.9 m at 5000 ms a little way up the far wall
# and 14.4 m at 5500 ms back near the floor. `move:l` at 4500 ms is the away key on that far wall.
# ski_board_f_lock_tilt.sh shows a settled tilt on a flat wall.
# Correct: the suit high on the wall, then lower in the pipe, then on the pipe floor, with the board
# along its line and no part of the suit or board inside the pipe. Wrong: the same height in all
# three shots.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/ski_board_e_lock_steer}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --map ubd_skatepark \
    --suit medium \
    --spawn-xy -40000,132000,14500 \
    --camera free \
    --camera-frame world \
    --camera-at -48000,132000,22000 \
    --look-at -25000,132000,14000 \
    --size 1280x720 \
    --do "look:45,0@0,ski:8000@0,attach:8000@0,move:f:1800@0,jet:1800@0,look:0,0@2500,move:r:800@3000,move:l:1500@4500" \
    --at 3000,4000,5500
