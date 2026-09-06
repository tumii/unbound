#!/usr/bin/env bash
# PLAN-visual-fidelity-weapons-arm, playtest step 2: chaingun M is a short block with five
# barrels on a ring; two ticks 80ms apart (well past the 150ms slot-switch animation and the
# fire_hold's own start, so both land mid-sustained-fire) show the barrel ring rotated by more
# than a full step (80/50 fire_cooldowns * 72 degrees =~ 115 degrees). Round-2 art-critic finding:
# the previous ticks (150,200) sampled inside the slot switch, before the first shot, so the two
# frames were byte-identical. First person (round-1 fix) puts the held weapon front and center,
# close to camera. Wrong: barrels static (or not visible) across the two shots. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary (never builds
# it itself).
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
    --at 700,780
