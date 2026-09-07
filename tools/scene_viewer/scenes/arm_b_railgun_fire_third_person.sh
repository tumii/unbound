#!/usr/bin/env bash
# PLAN-arm-alternatives, playtest steps 1-2: the arm slot equipped as the railgun (--arm-item
# weapon, a cyan cylinder in --weapons' sixth/arm slot) drawn above the RIGHT shoulder once
# selected (switch:5), and an instant cyan streak on fire that fades over ~1.5s. 150ms: held,
# pre-fire (right-shoulder mount, mirrored from the large slot's top-left). 220ms: just fired
# (muzzle streak visible). 400/900ms: the trail fading. 1600ms: trail fully gone (fired at 200ms +
# the 1.5s window). Companion: arm_c_railgun_fire_side.sh (fixed side orbit, same shot). Wrong: the
# box on the LEFT shoulder, a visible slow-moving ball instead of an instant streak, a trail that
# vanishes before 900ms or still visible at 1600ms. Run `bazel build //tools/scene_viewer` first;
# this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/arm_b_railgun_fire_third_person}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit light \
    --arm-item weapon \
    --weapons melee,pistol,none,none,none,railgun \
    --camera third \
    --size 1280x720 \
    --do "switch:5@0,fire@200" \
    --at 150,220,400,900,1600
