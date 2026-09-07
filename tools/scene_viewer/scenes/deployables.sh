#!/usr/bin/env bash
# PLAN-deployables: the two new deployable kinds rendered at once -- a protector turret (tower +
# dome + aimed barrel) and a mine (a flat disc), both placed near the agent, over the default HUD
# in third-person. Wrong: no barrel, a barrel that doesn't match the scripted aim_yaw/aim_pitch, a
# mine drawn as a box instead of a disc. Run `bazel build //tools/scene_viewer` first; this only
# runs the already-built binary (never builds it itself -- see STATUS.md "Scene viewer" for why it
# must run outside the sandbox).
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/deployables}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --hud default \
    --suit heavy \
    --camera third \
    --distance 4500 \
    --size 1280x720 \
    --deployables \
    --at 300
