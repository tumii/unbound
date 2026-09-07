#!/usr/bin/env bash
# PLAN-arm-alternatives (fix round 1, art-critic addition): the railgun idling in the back stack
# at its own lateral index (InventorySlot::k_arm, +200mm right of the small/medium/large boxes'
# own -100/0/+100mm run) when the arm slot is NOT equipped -- no --do at all, so current_slot
# stays melee (0) and the railgun never leaves its idle pose. A fixed back orbit so the whole
# stack (small/medium/large empty here, just the arm's own cyan cylinder) is visible clear of the
# back thruster sphere. Wrong: the cylinder missing entirely, sitting inside/overlapping the
# thruster sphere, or at the same lateral offset as another back-stack slot. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/arm_e_railgun_back_idle}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit light \
    --arm-item weapon \
    --weapons melee,pistol,none,none,none,railgun \
    --camera back \
    --distance 3000 \
    --size 1280x720 \
    --at 300
