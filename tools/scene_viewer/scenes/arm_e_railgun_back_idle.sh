#!/usr/bin/env bash
# PLAN-rail-idle-and-crosshair (re-shot; was PLAN-arm-alternatives fix round 1's "back stack"
# framing, stale since PLAN-weapon-presentation moved the arm-slot weapon's idle box off the
# k_back mount onto the hand-attached arm-chain pose): the railgun idling behind the right
# shoulder when the arm slot is NOT equipped -- no --do at all, so current_slot stays melee (0)
# and the railgun never leaves its idle pose. Its own tip is now capped at
# idleArmWeaponTopZ (the same box's own top z held level, aiming straight forward) instead of
# towering over the head, so the highest point sits a bit above the shoulder line, never above
# the helmet. Companion: arm_j_railgun_idle_side.sh (same pose, side camera -- confirms the box
# sits behind the shoulder, not poking out to the side). Wrong: the cylinder missing entirely,
# its tip above the helmet, or buried inside the back/shoulder geometry. Run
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
