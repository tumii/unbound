#!/usr/bin/env bash
# PLAN-rail-idle-and-crosshair, side-camera companion to arm_e_railgun_back_idle.sh: the same idle
# railgun (arm slot not equipped, current_slot stays melee) from a side orbit, so the box's own
# lowered position behind the shoulder reads clearly in profile -- the tip a hand's width above
# the shoulder line, never above the helmet, and clear of the shoulder thruster below it. Wrong:
# the cylinder poking out to the side rather than tucked behind the back, its tip above the
# helmet, or buried in the shoulder/back geometry. Run `bazel build //tools/scene_viewer` first;
# this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/arm_j_railgun_idle_side}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit light \
    --arm-item weapon \
    --weapons melee,pistol,none,none,none,railgun \
    --camera side \
    --distance 3000 \
    --size 1280x720 \
    --at 300
