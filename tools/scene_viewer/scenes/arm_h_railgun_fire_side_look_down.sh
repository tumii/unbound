#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The `look:0,-40` sibling of arm_g_railgun_fire_side_look_up.sh -- same side-orbit
# shoulder-mount/streak shot, aimed 40 degrees DOWN before firing, so the beam muzzle reconstruction
# (see that scene's comment) reads correctly in both pitch directions, not just up. Wrong: a beam
# pitched far more (or less) than ~40 degrees down from the shoulder mount, a beam that does not
# visibly track the look angle at all, no streak. Run `bazel build //tools/scene_viewer` first; this
# only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/arm_h_railgun_fire_side_look_down}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit light \
    --arm-item weapon \
    --weapons sword,pistol,none,none,none,railgun \
    --box 40000 \
    --camera side \
    --distance 8000 \
    --size 1280x720 \
    --do "switch:5@0,look:0,-40@0,fire@600" \
    --at 600,605,610,615,650,1000,2200
