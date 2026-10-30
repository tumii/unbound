#!/usr/bin/env bash
# Smoke check: chaingun M firing continuously, level, side camera at 4 m and 1080p so the tapered cone
# tracer (ui::buildTracerCones) resolves as a continuous line of fire rather than dots with gaps, on
# the 400 m floor so the rounds fly out as a stream. 500/600ms are both well past the 150ms
# slot-switch animation and fire_hold's own start, so several rounds' cone chains are laid down at
# once. Wrong: dots/beads instead of a solid tapered line, or a gap at every shot boundary.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/weapons_i_chaingun_m_tracer_side}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit heavy \
    --map flat \
    --weapons melee,pistol,chaingun_s,chaingun_m,chaingun_l \
    --camera side \
    --distance 4000 \
    --size 1920x1080 \
    --do "look:0,0@0,switch:3@0,fire_hold:1000@100" \
    --at 500,600
