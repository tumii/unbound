#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Smoke check: chaingun M firing continuously, level, side camera at 4 m and 1080p so the tapered
# cone tracer (ui::buildTracerCones) resolves as a continuous line of fire rather than dots with
# gaps, on the 400 m floor so the rounds fly out as a stream. The first round leaves at 600ms, then
# one every 50ms (`scene_trace`), so 900/1080ms show seven and more rounds in the air. Wrong:
# dots/beads instead of a solid tapered line, or a gap at every shot boundary. Run `bazel build
# //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/weapons_i_chaingun_m_tracer_side}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit heavy \
    --map flat \
    --weapons sword,pistol,chaingun_s,chaingun_m,chaingun_l \
    --camera side \
    --distance 4000 \
    --size 1920x1080 \
    --do "look:0,0@0,switch:3@0,fire_hold:1000@100" \
    --at 900,1080
