#!/usr/bin/env bash
# PLAN-utility-arm-rig, playtest step 4: a heavy draws its mortar (position 4). Correct: at 50 the
# mortar hangs down-back from the short two-segment arm on the pack's top left; it swings up over
# the left shoulder with the arm on it. Wrong: a gap between the grip and the mortar while it hangs
# or swings; the mortar through the head.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/rig_d_large_heavy}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit heavy \
    --camera side \
    --size 1280x720 \
    --do switch:4@100 \
    --at 50,175,250
