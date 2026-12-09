#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Running: each suit holds a gun it carries at a level look on the flat map, at 1280x720. Output:
# <out>/<suit>_<shot>/.
# - run_forward (side view): running forward from 200 ms, sampled every 40 ms from 3000 to 3440 ms,
#   one cycle at top speed.
# - run_sideways (front view from 6 m, both feet and the ground in frame): running to the right,
#   sampled likewise.
# - medium_start (side view, medium only): the start-up from standing, every 40 ms from 300 to 1100
#   ms; the feet fall into step and the strides lengthen.
# Correct: a run at about two strides a second, a long reach, heels kicking up behind, both feet in
# the air between landings; sideways a quick side run with the feet on their own sides; the upper
# body, gun and hands as when standing but a few centimetres lower. Wrong: fast scurrying or a walk;
# a knee bent backward; the legs crossing (an X from the front). Extra arguments after the output
# directory go to the scene viewer (`--body-motion off` shows the rigid legs). Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/gait_a_run"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
at="3000,3040,3080,3120,3160,3200,3240,3280,3320,3360,3400,3440"
for suit in light medium heavy; do
    if [[ "$suit" == light ]]; then
        weapons="sword,pistol,none,none,none,none"
        largest_slot=1
    else
        weapons="sword,pistol,chaingun_s,chaingun_m,none,none"
        largest_slot=3
    fi
    bazel-bin/tools/scene_viewer/scene_viewer \
        --out "$out/${suit}_run_forward" \
        --suit "$suit" \
        --weapons "$weapons" \
        --camera side \
        --distance 3500 \
        --size 1280x720 \
        --map flat \
        --do "switch:${largest_slot}@0,move:f:3500@200" \
        --at "$at" \
        "$@"
    bazel-bin/tools/scene_viewer/scene_viewer \
        --out "$out/${suit}_run_sideways" \
        --suit "$suit" \
        --weapons "$weapons" \
        --camera front \
        --distance 6000 \
        --size 1280x720 \
        --map flat \
        --do "switch:${largest_slot}@0,move:r:3500@200" \
        --at "$at" \
        "$@"
done
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out/medium_start" \
    --suit medium \
    --weapons sword,pistol,chaingun_s,chaingun_m,none,none \
    --camera side \
    --distance 3500 \
    --size 1280x720 \
    --map flat \
    --do "switch:3@0,move:f:3500@200" \
    --at "$(seq -s, 300 40 1100)" \
    "$@"
