#!/usr/bin/env bash
# A reversal: each suit runs left from 200 ms, then right from 900 ms, seen from the front at
# 1280x720 on open ground. Output: <out>/<suit>/. Correct: the left foot lands out left, then the
# body moves away from it, with the upper body following the input at once. Wrong: feet snapping,
# legs collapsing together at the change, or the upper body lagging. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/gait_b_reversal}"
for suit in light medium heavy; do
    bazel-bin/tools/scene_viewer/scene_viewer --out "$out/$suit" --suit "$suit" \
        --camera front --distance 6000 --size 1280x720 --map drop --spawn-xy 60000,0 \
        --do "move:l:700@200,move:r:700@900" \
        --at 900,940,980,1020,1060,1100,1140,1180,1220
done
