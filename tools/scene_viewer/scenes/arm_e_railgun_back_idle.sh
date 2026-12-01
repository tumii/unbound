#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# ISSUE 26-09-07-16 Scene pictures: railgun back stack, protector arm, thruster
# The arm-slot railgun idling while the arm slot is NOT equipped (no --do, the melee slot stays
# current): it hangs down and back from the two-segment weapon arm (up from the pack top, then
# straight back), gripped at the rear end of its bottom face, top face away from the pack, at the
# suit's idle hang angle. Companion: arm_j_railgun_idle_side.sh. Wrong: a gap between the arm's end
# and the railgun, the railgun buried in the back. The tip may stand above the helmet top: the
# idle cap follows the held pose's top. Run `bazel build //tools/scene_viewer` first; this only
# runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/arm_e_railgun_back_idle}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit light \
    --arm-item weapon \
    --weapons sword,pistol,none,none,none,railgun \
    --camera back \
    --distance 3000 \
    --size 1280x720 \
    --at 300
