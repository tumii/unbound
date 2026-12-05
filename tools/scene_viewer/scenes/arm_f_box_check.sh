#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# An isolated sanity check that `--box` renders a cube, with a box_ahead short enough to sit inside
# the side camera's frame: a 40m or 10m box_ahead needs 78.7/51.3 degrees, well past the ~44 degree
# half-angle of a --distance 8000 side camera at 16:9 (arm_c/arm_d use their longer distances for
# other reasons). The box is a genuine `GameMap::structures` entry, read by both `worldSolids`
# (collision) and `StructureRenderer`/`buildStructureMesh` (render). A 5m box_ahead at this same 8m
# camera distance needs only ~32 degrees, comfortably inside frame.
# 100ms: idle (no --do at all), the box should be a plainly visible solid-colored cube at the
# ego's height on the stage's pillar top, ahead-and-to-the-side of the suit. Wrong: no cube anywhere
# in frame (a render/wiring regression).
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/arm_f_box_check}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit light \
    --box 5000 \
    --camera side \
    --distance 8000 \
    --size 1280x720 \
    --at 100
