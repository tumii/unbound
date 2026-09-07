#!/usr/bin/env bash
# PLAN-arm-alternatives: same shot as arm_b_railgun_fire_third_person.sh, from a fixed side orbit
# (--camera side/--distance, not the mouselook third-person camera) so the right-shoulder mount's
# lateral offset and the muzzle streak's departure angle read clearly in profile. 150ms: held,
# pre-fire. 220ms: just fired. 900ms: trail fading. Wrong: the box on the LEFT shoulder, the streak
# leaving from the hand/hip instead of the shoulder. Run `bazel build //tools/scene_viewer` first;
# this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/arm_c_railgun_fire_side}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit light \
    --arm-item weapon \
    --weapons melee,pistol,none,none,none,railgun \
    --camera side \
    --distance 3000 \
    --size 1280x720 \
    --do "switch:5@0,fire@200" \
    --at 150,220,900
