#!/usr/bin/env bash
# PLAN-arm-alternatives, playtest steps 1-2 (PLAN-rail-beam-visibility, art-critic round 1 fix:
# this scene's own --at list never captured the fire tick itself, so the 3D backend's beam cache
# (renderer3d_impl.cpp's updateBeamTrail, seeded only from a LIVE sighting in FrameScene::
# projectiles) was never created and no beam ever drew at any later --at time, regardless of the
# alpha curve -- scene_viewer.cpp only calls the render pipeline at a scripted --at tick, and the
# rail slug's own flight/impact resolves within its own single spawn tick, so missing that one
# tick meant missing the round forever; 200 (the fire tick itself, matching fire@200) is now in the
# list): the arm slot equipped as the railgun (--arm-item weapon, a cyan cylinder in --weapons'
# sixth/arm slot) drawn above the RIGHT shoulder once selected (switch:5), and an instant cyan
# streak on fire, full bright for 1.3s then fading out over the next 0.2s (render/visuals.hpp's
# k_beam_hold_ns/k_beam_fade_ns). 150ms: held, pre-fire (right-shoulder mount, mirrored from the
# large slot's top-left). 200ms: the fire tick itself (muzzle streak laid down). 220/900ms: still
# fully held (well inside the 1.3s hold). 1600ms: mid-fade (1.4s after the shot, inside the 0.2s
# fade window). 1750ms: gone (1.55s after the shot, past the 1.5s hold+fade window). Companion:
# arm_c_railgun_fire_side.sh (fixed side orbit, same shot, longer sight line down the beam).
# Wrong: the box on the LEFT shoulder, a visible slow-moving ball instead of an instant streak, no
# streak at 200/220ms, a streak still full bright at 1600ms or still visible at all at 1750ms. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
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
    --at 150,200,220,900,1600,1750
