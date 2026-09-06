#!/usr/bin/env bash
# PLAN-visual-fidelity-weapons-arm, playtest step 2: chaingun M is a short block with five
# barrels on a ring; the two shots 50ms apart (one fire_cooldown) show the barrel ring rotated by
# a full step (360/5 = 72 degrees). Round-1 art-critic finding: the previous third-person framing
# left the held weapon out of frame (and too small/far to show the rotation at all) -- first
# person puts it front and center, close to camera. Wrong: barrels static (or not visible) across
# the two shots. Run `bazel build //tools/scene_viewer` first; this only runs the already-built
# binary (never builds it itself).
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/weapons_b_chaingun_m_firing}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit heavy \
    --weapons melee,pistol,chaingun_s,chaingun_m,chaingun_l \
    --camera first \
    --size 1280x720 \
    --do "switch:3@0,fire_hold:1000@100" \
    --at 150,200
