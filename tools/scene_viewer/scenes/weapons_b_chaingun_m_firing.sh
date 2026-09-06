#!/usr/bin/env bash
# PLAN-visual-fidelity-weapons-arm, playtest step 2: chaingun M is a short block with five
# barrels on a ring; the two shots 30ms apart (fire_hold's own cooldown) show the barrel ring
# rotated by a visible fraction (one shot = 72 degrees, 30ms is about 43 degrees of that). Wrong:
# barrels static across the two shots. Run `bazel build //tools/scene_viewer` first; this only
# runs the already-built binary (never builds it itself).
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/weapons_b_chaingun_m_firing}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit heavy \
    --weapons melee,pistol,chaingun_s,chaingun_m,chaingun_l \
    --camera front \
    --distance 2500 \
    --size 1280x720 \
    --do "switch:3@0,fire_hold:1000@100" \
    --at 400,430
