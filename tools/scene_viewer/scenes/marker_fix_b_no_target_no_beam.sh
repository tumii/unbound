#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The ego (team 1) places a marker (throw@100) with nobody hostile in the scene, seen from the side.
# Frames: 90 (before the placement), 300, 1500, 2500, 2510, 2600. A targetless marker draws no beam.
# Correct: the turret prop with its emitter ball and NO beam from 300 on.
# Wrong: any beam from the emitter.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/marker_fix_b_no_target_no_beam"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit medium \
    --ego-team 1 \
    --arm-item marker \
    --camera side \
    --distance 8000 \
    --size 1280x720 \
    --do throw@100 \
    --at 90,300,1500,2500,2510,2600 \
    "$@"
