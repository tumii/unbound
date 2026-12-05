#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# A near aim point, seen from the side. The medium looks 20 degrees down; the scripted aim point
# sits 10 m along that look ray from the eye (scene_runner's aimTargetFor), below the ground, so the
# look ray meets the ground about 5 m ahead. chaingun M fires every 50 ms from the 410 ms tick while
# fire is held (400 to 1200 ms), so each frame (900, 1000, 1100 ms) catches the stream of recent
# rounds. Every frame must show: the held chaingun M pointing from its firing position down toward
# the aim point, steeper than the view (not level, not parallel to the view); the rounds leaving the
# drawn ring-top barrel and travelling along that same line down into the ground ahead of the suit.
# Wrong: the gun level or parallel to the view while the rounds fly downward; rounds starting
# between the barrels or in the chest. Run `bazel build //tools/scene_viewer` first; this only runs
# the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/weapons_i_near_target_side}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit medium \
    --weapons sword,pistol,chaingun_m \
    --camera side \
    --distance 3000 \
    --size 1280x720 \
    --do "switch:2@0,look:0,-20@0,fire_hold:800@400" \
    --at 900,1000,1100
