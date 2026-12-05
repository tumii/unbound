#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Side-camera companion to arm_e_railgun_back_idle.sh: the same idle railgun in profile -- hanging
# down and back behind the pack from the two-segment arm's end, tilted back by the suit's idle hang
# angle. Wrong: the railgun poking out to the side, a gap at the grip, the railgun inside the pack
# or the resting guns. Run `bazel build //tools/scene_viewer` first; this only runs the
# already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/arm_j_railgun_idle_side}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit light \
    --arm-item weapon \
    --weapons sword,pistol,none,none,none,railgun \
    --camera side \
    --distance 3000 \
    --size 1280x720 \
    --at 300
