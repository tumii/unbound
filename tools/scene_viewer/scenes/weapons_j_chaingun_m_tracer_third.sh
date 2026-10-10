#!/usr/bin/env bash
# ISSUE 26-09-16-07 Weapon scene scripts: re-aim, retime and add shots
# Companion to weapons_i_chaingun_m_tracer_side.sh -- same sustained chaingun M burst, third-person
# (over-the-shoulder) camera instead of the fixed side orbit, so the cone tracer's own look is
# checked from the angle the real game actually plays from. Wrong: dots/beads instead of a solid
# tapered line, or the ego's own stream filling the frame (over-corrected). Run `bazel build
# //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/weapons_j_chaingun_m_tracer_third}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit heavy \
    --weapons melee,pistol,chaingun_s,chaingun_m,chaingun_l \
    --camera third \
    --size 1280x720 \
    --do "switch:3@0,fire_hold:1000@100" \
    --at 500,600
