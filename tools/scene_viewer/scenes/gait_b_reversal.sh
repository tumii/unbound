#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# A reversal: each suit runs left from 200 ms, then right from 900 ms, on the flat map at 1280x720.
# Output: <out>/<suit>_front/ and <out>/<suit>_side/ (close around the plant). Correct: the left
# foot lands out left and stays down, heel rising, until the body is well past its turning point
# (at least about 13 cm) and the foot leaves at the edge of its reach, heel up, with no jump, with
# the upper body following the input at once. Wrong: feet snapping, the foot gone before the body
# has turned, legs collapsing together at the change, or the upper body lagging. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/gait_b_reversal}"
for suit in light medium heavy; do
    bazel-bin/tools/scene_viewer/scene_viewer --out "$out/${suit}_front" --suit "$suit" \
        --camera front --distance 6000 --size 1280x720 --map flat \
        --do "move:l:700@200,move:r:700@900" \
        --at 900,940,980,1020,1040,1050,1060,1100,1140,1180,1220
    bazel-bin/tools/scene_viewer/scene_viewer --out "$out/${suit}_side" --suit "$suit" \
        --camera side --distance 2500 --size 1280x720 --map flat \
        --do "move:l:700@200,move:r:700@900" \
        --at 1020,1030,1040,1050,1060,1070,1080
done
