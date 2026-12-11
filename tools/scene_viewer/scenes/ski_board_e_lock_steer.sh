#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Steering a ski lock on the straight half-pipe of `--map ubd_skatepark` (see ski_board_d_half_pipe.sh):
# a medium suit, viewing along +x with the wall at +y, jets onto the wall and locks; the right key
# then steers away from the wall, down off the lock and across the pipe floor; from 4500 ms the
# suit stays on the pipe floor under `move:l`.
# ski_board_f_lock_tilt.sh shows a settled tilt on a flat wall.
# Correct: the suit high on the wall, then lower in the pipe, then on the pipe floor, with the board
# along its line and no part of the suit or board inside the pipe. Wrong: the same height in all
# three shots.
# expect: always agent0.ski_locked == 1 during 2500..3000
# expect: agent0.z@3000 > agent0.z@4000
# expect: agent0.z@4000 > agent0.z@4500
# expect: agent0.z@4500 - min(agent0.z during start..end) < 1m
# expect: never agent0.ski_locked == 1 during 4000..5500
# expect: always agent0.skiing == 1 during 4000..5500
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
scene="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/$(basename "${BASH_SOURCE[0]}")"
if [[ -z "${SCENE_TRACE:-}" ]]; then
    cd "$(git rev-parse --show-toplevel)"
fi
trace="${SCENE_TRACE:-bazel-bin/tools/scene_viewer/scene_trace}"

args=(
    --map ubd_skatepark
    --suit medium
    --spawn-xy -40000,132000,14500
    --camera free
    --camera-frame world
    --camera-at -48000,132000,22000
    --look-at -25000,132000,14000
    --size 1280x720
    --do "look:45,0@0,ski:8000@0,attach:8000@0,move:f:1800@0,jet:1800@0,look:0,0@2500,move:r:800@3000,move:l:1500@4500"
    --at 3000,4000,5500
)
"$trace" --out /dev/null "${args[@]}" --expect "$scene" --verify-determinism

# Pictures need a display; a test stops here.
if [[ -n "${SCENE_TRACE:-}" ]]; then
    exit 0
fi
out="${1:-/tmp/unbound_sv/ski_board_e_lock_steer}"
bazel-bin/tools/scene_viewer/scene_viewer --out "$out" "${args[@]}"
