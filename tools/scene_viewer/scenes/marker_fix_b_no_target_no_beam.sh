#!/usr/bin/env bash
# PLAN-marker-turret-fixes, playtest step 2: the ego (team 1) places a marker (throw@100) with
# nobody hostile in the scene. Frames: 100 (before the placement), 1500 and 2500 (the turret
# stands). Before this plan a targetless marker drew a frozen 100 m beam along its aim; now it
# draws none. Correct: the turret prop with its emitter ball and NO beam in the 1500/2500
# frames. Wrong: any beam from the emitter.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/marker_fix_b_no_target_no_beam}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit medium \
    --ego-team 1 \
    --arm-item marker \
    --camera back \
    --distance 9000 \
    --size 1280x720 \
    --do throw@100 \
    --at 100,1500,2500
