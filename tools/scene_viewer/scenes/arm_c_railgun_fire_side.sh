#!/usr/bin/env bash
# PLAN-arm-alternatives, playtest steps 1-2 ("rail_tick", fix round 2, art-critic re-time): the
# arm-slot railgun's right-shoulder mount and its fire streak, from a fixed side orbit
# (--camera side/--distance, not the mouselook third-person camera) wide enough to frame both the
# suit and a 40m box the slug flies toward, so the trail's own length/fade actually reads (the box
# itself is well outside this camera's own FOV at 40m -- see arm_f_box_check.sh -- this scene is
# about the shoulder mount and the streak, not the box). Fix round 2: the trail used to be built
# only from LIVE projectiles (s.projectiles), so the railgun's ~50m/tick slug -- fired and
# resolved against a solid within its own spawn tick -- was never live long enough to leave any
# visible mark at all; the fix draws every retained trail (visuals.hpp's TrailEntry is documented
# to outlive its projectile) so the streak now persists and fades over its own 1.5s window
# regardless. 600ms: the fire tick itself (fired@600 -- pip just emptied, streak from the shoulder
# already laid down this same tick, since the slug's own flight/impact resolves within it).
# 605/610/615ms: sub-tick frames a few ms apart, showing the still-fresh streak (near-full alpha,
# no more movement since the slug already died). 650ms: 50ms on, clearly fading. 1000ms: further
# faded. 2200ms: gone (600ms + the 1.5s window). Companion: arm_b_railgun_fire_third_person.sh (the
# actual gameplay camera, same shot); arm_e_railgun_back_idle.sh (the idle back-stack box, no
# camera/box needed for that one). Wrong: no streak at all at 600-650ms (fix round 2's own bug), the
# box on the LEFT shoulder, a visible slow-moving ball instead of an instant streak, a trail still
# visible at 2200ms. Run `bazel build //tools/scene_viewer` first; this only runs the already-built
# binary.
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
    --at 600,605,610,615,650,1000,2200
