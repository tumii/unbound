#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The undersuit in motion -- each suit seen from the side at 1280x720 holding its largest hand-held
# gun, armour on and off (`--mesh-armor`). Output: <out>/<suit>_<armor>_<shot>/.
# - stride: walking forward from 200 ms, at 150 ms (standing) and 400, 550, 700, 850 ms.
# - look_up / look_down: the look raised to +89 or lowered to -89 degrees at 200 ms, at 150 and
#   600 ms.
# - ski: skiing from 100 ms for 1.5 s, at 400 and 900 ms.
# Correct: the plain undersuit and the optics move rigidly with their bones; no gap at the waist or
# the neck. Known and accepted: scale mail and chevrons may cut into or float over the undersuit.
# Extra arguments after the output directory go to the scene viewer. Run `bazel build
# //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/anatomy/anatomy_d_motion"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
for suit in light medium heavy; do
    if [[ "$suit" == light ]]; then
        weapons="sword,pistol,grenade_launcher_s,none,none,none"
        largest_slot=2
    else
        weapons="sword,pistol,chaingun_s,chaingun_m,none,none"
        largest_slot=3
    fi
    for armor in on off; do
        for shot in stride look_up look_down ski; do
            case "$shot" in
                stride)
                    actions="switch:${largest_slot}@0,move:f:800@200"
                    at="150,400,550,700,850"
                    ;;
                look_up)
                    actions="switch:${largest_slot}@0,look:0,89@200"
                    at="150,600"
                    ;;
                look_down)
                    actions="switch:${largest_slot}@0,look:0,-89@200"
                    at="150,600"
                    ;;
                ski)
                    actions="switch:${largest_slot}@0,ski:1500@100"
                    at="400,900"
                    ;;
            esac
            bazel-bin/tools/scene_viewer/scene_viewer \
                --out "$out/${suit}_${armor}_${shot}" \
                --suit "$suit" \
                --weapons "$weapons" \
                --camera side \
                --distance 3500 \
                --size 1280x720 \
                --do "$actions" \
                --at "$at" \
                --suit-model mesh \
                --mesh-armor "$armor" \
                "$@"
        done
    done
done
