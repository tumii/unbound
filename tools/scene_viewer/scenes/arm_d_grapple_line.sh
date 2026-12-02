#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# A single F tap (throw@200, a one-tick press then release) at a 2m-cube box 5m straight ahead
# (--box 5000, the agent's default view_yaw-0 facing). The press commits the grapple's charge and
# the tap launches the hook once the charge reaches the 500 ms spin-up, about 700ms; the hook then
# flies a slight arc for a few ticks (4 m at about 80 m/s) and holds on the box's near face -- a
# k_world rope, not a timed line -- until a second F tap (throw@2000) cuts it. Shot from a fixed
# side orbit (--camera side/--distance 12000, not the mouselook third-person camera) so the rope's
# own angle and endpoint read clearly in profile: the camera's ~44 degree horizontal half-FOV would
# not frame a --box 10000 at --distance 8000 (atan(10/8) = 51.3 degrees), while --box 5000 at 12m
# needs only ~23 degrees, so both the box and the rope's endpoint on its face are in frame.
# 150ms: idle, before the tap. 500ms: the launcher swinging up, no line yet. 720ms: the hook in
# flight, the line growing from the hand toward the box. 900/1300/1990ms: attached (a k_world hook
# does not count down), the pre-tensioned rope pulling the agent toward the box. 2000ms: the cut tap
# (throw_held is a level, so this same tick's press consumes the cut -- see step()'s cut rule).
# 2050ms: rope gone.
# Wrong: no box at all in frame, a line before about 700ms, the line ending short of or past the
# box's face or in mid-air once attached, gone before 2000ms, still visible at 2050ms, or never
# appearing at all.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/arm_d_grapple_line}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit light \
    --arm-item grapple \
    --box 5000 \
    --camera side \
    --distance 12000 \
    --size 1280x720 \
    --do throw@200,throw@2000 \
    --at 150,500,720,900,1300,1990,2050
