#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# ISSUE 26-10-01-19 Marker/turret test and script nits
# The ego (team 1) places a marker (throw@100) with a standing enemy (team 2) at x=6000, y=2000 on
# the 16 m flat floor, seen from the side. Frames: 90 (before the placement), 300, 1500, 2500, 2510,
# 2600. Correct: from 1500 on the beam runs from the emitter ball to the enemy, and its end is
# identical in the 2500, 2510 and 2600 frames (the landing rule: no shimmer). Wrong: a beam end that
# moves between those frames, or no beam. A second run with `--camera top` appended is optional.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/marker_fix_a_beam_rests_on_enemy}"
shift || true
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --map flat \
    --suit medium \
    --ego-team 1 \
    --arm-item marker \
    --agent "team=2,x=6000,y=2000" \
    --camera side \
    --distance 12000 \
    --size 1280x720 \
    --do throw@100 \
    --at 90,300,1500,2500,2510,2600 \
    "$@"
