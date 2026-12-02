#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The utility arm's throw cycle: 100ms: idle, segment 1 up from the pack top, segment 2 straight
# back, the long forearm hanging down and back; then a short charge toward fling-ready (both outer
# segments back and to the right); at the release the arm stands up-right with the forearm pointing
# ahead above the head and the grenade leaves from its tip; the forearm swings 30 degrees down, then
# the arm swings back over the right shoulder to idle. Re-run by hand with `--camera side` added for
# the second angle. Wrong: arm through the head, the grenade appearing away from the hand, the arm
# jumping between frames inside a phase. Run `bazel build //tools/scene_viewer` first; this only
# runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/arm_a_throw}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit heavy \
    --camera back \
    --distance 3500 \
    --size 1280x720 \
    --do throw@100 \
    --at 100,350,600,660,800,1100
