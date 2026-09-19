#!/usr/bin/env bash
# PLAN-rail-beam-visibility, art-critic round 1: the fixed side-orbit companion to
# arm_b_railgun_fire_third_person.sh, timed to walk through the whole hold-then-fade curve
# (render/visuals.hpp's k_beam_hold_ns/k_beam_fade_ns: 1.3s full bright, then a 0.2s linear fade)
# from a shot fired at 200ms instead of arm_c_railgun_fire_side.sh's 600ms, so every --at value
# below is also the elapsed time (ms) since the shot. 150ms: held, pre-fire. 200ms: the fire tick
# itself -- REQUIRED so the 3D backend's beam cache (renderer3d_impl.cpp's updateBeamTrail) is ever
# seeded at all: scene_viewer.cpp only builds a frame at a scripted --at tick, and the rail slug's
# own flight/impact resolves within its own single spawn tick, so an --at list that skips the fire
# tick itself never sees the round live and never draws a beam at any later time either (the bug
# arm_b_railgun_fire_third_person.sh had before this same fix). 220/900ms: well inside the 1.3s
# hold, full bright. 1450ms: 1.25s after the shot, still just inside the hold. 1600ms: 1.4s after
# the shot, mid-fade (inside the 0.2s fade window, noticeably dimmer than 1450ms). 1750ms: 1.55s
# after the shot, past the 1.5s hold+fade window -- gone. Wrong: no streak at 200/220ms, the streak
# equally bright at 1450 and 1600ms (no fade), a streak still visible at 1750ms. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/arm_i_railgun_beam_hold_then_fade_side}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit light \
    --arm-item weapon \
    --weapons melee,pistol,none,none,none,railgun \
    --box 40000 \
    --camera side \
    --distance 8000 \
    --size 1280x720 \
    --do "switch:5@0,fire@200" \
    --at 150,200,220,900,1450,1600,1750
