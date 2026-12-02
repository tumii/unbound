#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The side-orbit companion to arm_b_railgun_fire_third_person.sh, timed to walk through the whole
# hold-then-fade curve (render/visuals.hpp's k_beam_hold_ns/k_beam_fade_ns: 1.3s full bright, then a
# 0.2s linear fade) from a shot fired at 600ms, once the arm is ready; every --at value minus 600 is
# the time since the shot.
# 550ms: held, pre-fire. 600ms: the fire tick. 620/1300ms: well inside the 1.3s hold, full bright.
# 1850ms: 1.25s after the shot, still just inside the hold. 2000ms: 1.4s after the shot, mid-fade
# (noticeably dimmer than 1850ms). 2150ms: 1.55s after the shot, past the 1.5s hold+fade window: gone.
# Wrong: no streak at 600/620ms, the streak equally bright at 1850 and 2000ms (no fade), a streak
# still visible at 2150ms.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/arm_i_railgun_beam_hold_then_fade_side}"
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
    --at 550,600,620,1300,1850,2000,2150
