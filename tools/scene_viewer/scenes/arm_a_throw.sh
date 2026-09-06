#!/usr/bin/env bash
# PLAN-visual-fidelity-weapons-arm, playtest step 5: the throwing arm's cycle -- 100ms: folded on
# the back between the shoulders; 350ms: half wound, hand rising behind the right shoulder; 600ms:
# fully cocked; 660ms: hand over the right shoulder toward the front-right (just released); 800ms:
# returning; 1100ms: folded again. Re-run by hand with `--camera side` added for the second angle.
# Wrong: arm through the head, hand not reaching the front at 660ms, arm jumping at 600 or 1020ms.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/arm_a_throw}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit heavy \
    --camera back \
    --distance 3500 \
    --size 1280x720 \
    --do throw@100 \
    --at 100,350,600,660,800,1100
