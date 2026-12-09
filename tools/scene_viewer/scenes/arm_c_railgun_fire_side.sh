#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The arm-slot railgun's right-shoulder mount and its fire streak, from a fixed side orbit (--camera
# side/--distance, not the mouselook third-person camera) wide enough to frame both the suit and a
# 40m box the slug flies toward, so the trail's own length and hold-then-fade actually read (the box
# itself is well outside this camera's own FOV at 40m -- see arm_f_box_check.sh -- this scene is
# about the shoulder mount and the streak, not the box). The railgun's ~50m/tick slug is fired and
# resolved against a solid within its own spawn tick, so it is never live long enough to leave a
# mark on its own; the render draws every retained trail (visuals.hpp's TrailEntry is documented to
# outlive its projectile), so the streak persists: a beam trail holds full bright for 1.3s, then
# fades linearly to 0 over the next 200ms (visuals.hpp beamTrailAlpha), gone 1.5s after the shot.
# 600ms: the fire tick itself (fired@600 -- pip just emptied, streak from the shoulder already laid
# down this same tick, since the slug's own flight/impact resolves within it). 605/610/615ms:
# sub-tick frames a few ms apart, showing the fresh streak (full bright, no more movement since the
# slug already died). 650ms and 1000ms: still full bright (inside the 1.3s hold). 2200ms: gone
# (600ms + the 1.5s window). Companion: arm_b_railgun_fire_third_person.sh (the actual gameplay
# camera, same shot); arm_e_railgun_back_idle.sh (the idle back-stack box, no camera/box needed for
# that one).
# Wrong: no streak at all at 600-1000ms, a streak dimmed at 650 or 1000ms, the box on the LEFT
# shoulder, a visible slow-moving ball instead of an instant streak, a trail still visible at
# 2200ms. Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/arm_c_railgun_fire_side}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit light \
    --arm-item weapon \
    --weapons sword,pistol,none,none,none,railgun \
    --box 40000 \
    --camera side \
    --distance 8000 \
    --size 1280x720 \
    --do "switch:5@0,fire@600" \
    --at 600,605,610,615,650,1000,2200
