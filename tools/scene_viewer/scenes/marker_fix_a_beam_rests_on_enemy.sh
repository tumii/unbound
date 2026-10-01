#!/usr/bin/env bash
# PLAN-marker-turret-fixes, playtest step 1: the ego (team 1) places a marker (throw@100) with a
# standing enemy (team 2) 15 m ahead. Frames: 100 (before the placement), 1500 and 2500 (the
# turret has settled), 2510 (one tick-ish later). Correct: the beam runs from the emitter ball to
# the enemy and its end is identical in the 2500 and 2510 frames (the landing rule: no
# shimmer). Wrong: a beam end that moves between 2500 and 2510, or no beam at all.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/marker_fix_a_beam_rests_on_enemy}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit medium \
    --ego-team 1 \
    --arm-item marker \
    --agent "team=2,x=15000" \
    --camera back \
    --distance 9000 \
    --size 1280x720 \
    --do throw@100 \
    --at 100,1500,2500,2510
