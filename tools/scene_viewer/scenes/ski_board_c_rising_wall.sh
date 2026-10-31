#!/usr/bin/env bash
# ISSUE 26-10-30-03 Ski lock pins the height: no steering up or down in pipes
# The ski lock on a long wall over a rising floor: `--structure box` gives a 40 m wall, `--structure
# wedge` a ramp along its foot rising toward -y, the way the medium suit glides once forward is held.
# Medium suit, the actions of ski_board_b_wall_lock.sh. Checked with `scene_trace` (the same
# arguments plus `--trace -`): ski_locked to about 5 s, the suit at a steady height over the ramp
# while the ramp rises toward it; about 7 m along the ramp reaches the board and the lock lets go.
# Correct: the board locked along the wall in all three shots, the ramp rising under it; no part of
# the suit or board inside the wall or the ramp. Wrong: the lock gone before the 4500 ms shot.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/ski_board_c_rising_wall}"
for size in 1280x720 1920x1080; do
    bazel-bin/tools/scene_viewer/scene_viewer \
        --out "$out/$size" \
        --map flat \
        --suit medium \
        --structure box:1700,0,2000,1000,20000,2000 \
        --structure wedge:-300,-8000,300,8000,2000,300,-90 \
        --camera free \
        --camera-at -6000,-2000,2000 \
        --look-at 0,1000,1000 \
        --size "$size" \
        --do "look:90,0@0,move:f:60@0,ski:6000@0,attach:6000@0,jet:250@0,thrust_z:u:250@0,move:f:5500@500" \
        --at 1000,3000,4500
done
