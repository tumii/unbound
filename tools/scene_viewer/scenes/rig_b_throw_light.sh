#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# A light throws a grenade held 600ms. Correct: while charging it pulls back up-and-behind the right
# shoulder (fling-ready at 500-600); released at 600, the arm swings over 60ms until at 660 it
# stands straight up-right with the forearm pointing ahead above the head, and the grenade appears
# at its tip on that tick; the forearm then swings 30 degrees down (about 720), back over the right
# shoulder (about 790) and to idle by 860. In first person the forearm shows at the top right around
# 660-720. Wrong: the grenade appearing away from the tip; the arm through the head; the forearm
# jumping between two frames 10ms apart. Run `bazel build //tools/scene_viewer` first; this only
# runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/rig_b_throw_light}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out/side" \
    --suit light \
    --camera side \
    --size 1280x720 \
    --do throw_hold:600@0 \
    --at 100,300,590,610,640,660,700,720,790,900

bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out/first" \
    --suit light \
    --camera first \
    --size 1280x720 \
    --do throw_hold:600@0 \
    --at 590,640,660,700,720
