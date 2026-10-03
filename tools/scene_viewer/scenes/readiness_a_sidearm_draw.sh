#!/usr/bin/env bash
# PLAN-weapon-readiness: a medium suit draws chaingun S (switch:2, the small carrier), then
# switches to the pistol on the side-arm carrier (switch:1) at 300ms, seen from the side.
# Correct: the pistol is in the right hand from 320ms (the 20ms side-arm draw) on; no human hand
# touches the chaingun after 300ms; the small pair's right member reaches toward the chaingun at
# 300ms, holds it beside the right flank from 310-320ms on and carries it down past the right hip
# (350, 400) onto the back, stowed by 450ms. Wrong: the chaingun snapping onto the back by 320ms;
# a hand still on the chaingun at 305-350ms; the chaingun hovering with no arm on it after 310ms;
# the chaingun swung out at shoulder height. Run `bazel build //tools/scene_viewer` first; this only
# runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/readiness_a_sidearm_draw}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit medium \
    --weapons melee,pistol,chaingun_s,disc_launcher_m,none,none \
    --camera side \
    --size 1280x720 \
    --do "switch:2@0,switch:1@300" \
    --at 300,305,320,350,400,450
