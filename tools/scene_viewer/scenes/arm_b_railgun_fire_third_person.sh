#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The arm slot equipped as the railgun (--arm-item weapon, a cyan cylinder in --weapons' sixth/arm
# slot) drawn above the RIGHT shoulder once selected (switch:5), and an instant cyan streak on fire,
# full bright for 1.3s then fading out over the next 0.2s (render/visuals.hpp's
# k_beam_hold_ns/k_beam_fade_ns). The arm must be ready before the shot: fire@600 fires, fire@200 does
# not. 550ms: held, pre-fire. 600ms: the fire tick. 620/1300ms: still fully held. 2000ms: mid-fade
# (1.4s after the shot). 2150ms: gone (1.55s after the shot). Companion:
# arm_c_railgun_fire_side.sh (same shot from the side).
# Wrong: the box on the LEFT shoulder, a visible slow-moving ball instead of an instant streak, no
# streak at 600/620ms, a streak still full bright at 2000ms or still visible at all at 2150ms.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/arm_b_railgun_fire_third_person}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit light \
    --arm-item weapon \
    --weapons sword,pistol,none,none,none,railgun \
    --camera third \
    --size 1280x720 \
    --do "switch:5@0,fire@600" \
    --at 550,600,620,1300,2000,2150
