#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Companion to weapons_i_chaingun_m_tracer_side.sh: the same sustained chaingun M burst, third-person
# (over-the-shoulder) camera, aimed up and to the left across the frame so the suit does not hide the
# stream, on the 400 m floor so the rounds fly out as a stream. The first round leaves at 600ms, then
# one every 50ms, so 900/1080ms show a stream. Wrong: dots/beads instead of a solid
# tapered line, or the ego's own stream filling the frame (over-corrected).
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/weapons_j_chaingun_m_tracer_third}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit heavy \
    --map flat \
    --weapons sword,pistol,chaingun_s,chaingun_m,chaingun_l \
    --camera third \
    --size 1280x720 \
    --do "look:0,12@0,switch:3@0,fire_hold:1000@100" \
    --at 900,1080
