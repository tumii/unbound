#!/usr/bin/env bash
# PLAN-flag: the flag carried in first person -- the team-2 patch snapped into a pose top-right of
# the view (heldFlagPose), the pole hanging down from it, the arm row reading "Flag" with one full
# pip. Wrong: the patch hides the crosshair or sits anywhere but the upper-right quadrant, the pole
# not vertical, no patch at all. Run `bazel build //tools/scene_viewer` first; this only runs the
# already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/flag_b_carried_first_person}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --hud default \
    --suit medium \
    --camera first \
    --size 1280x720 \
    --flags \
    --at 300
