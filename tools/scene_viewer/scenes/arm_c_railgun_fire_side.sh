#!/usr/bin/env bash
# PLAN-arm-alternatives, playtest steps 1-2 (fix round 1, art-critic re-time/recompose): the
# arm-slot railgun's right-shoulder mount and its fire streak, from a fixed side orbit
# (--camera side/--distance, not the mouselook third-person camera) wide enough to frame both the
# suit and a 40m box the slug flies toward, so the trail's own length/fade actually reads. 590ms:
# held, pre-fire (right-shoulder mount, mirrored from the large slot's top-left). 620ms: just
# fired (muzzle streak visible, fired at 600ms). 700/1000ms: the trail fading. 2200ms: trail fully
# gone (fired at 600ms + the 1.5s window). Companion: arm_b_railgun_fire_third_person.sh (the
# actual gameplay camera, same shot); arm_e_railgun_back_idle.sh (the idle back-stack box, no
# camera/box needed for that one). Wrong: the box on the LEFT shoulder, a visible slow-moving ball
# instead of an instant streak, a trail that vanishes before 1000ms or still visible at 2200ms.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/arm_c_railgun_fire_side}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit light \
    --arm-item weapon \
    --weapons melee,pistol,none,none,none,railgun \
    --box 40000 \
    --camera side \
    --distance 8000 \
    --size 1280x720 \
    --do "switch:5@0,fire@600" \
    --at 590,620,700,1000,2200
