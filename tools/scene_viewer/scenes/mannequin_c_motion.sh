#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Clipping under motion -- each suit seen from the side at 1280x720 and 1920x1080, holding its
# largest hand-held gun (the light's small grenade launcher, switch:2; the medium's and heavy's
# medium chaingun, switch:3). Output: <out>/<suit>_<size>_<shot>/.
# - stride: walking forward from 200 ms, at 150 ms (standing) and 400, 550, 700, 850 ms.
# - look_up / look_down: standing, the look raised to +89 or lowered to -89 degrees at 200 ms, at
#   150 ms (level) and 600 ms (settled).
# - ski: skiing from 100 ms for 1.5 s, at 400 and 900 ms.
# Correct: no limb, head or jaw passes through the torso or the other leg; the jaw stays clear of
# the yoke and chest looking down. Known and accepted: held guns and the arms holding them may touch
# the chest at steep looks; thrusters, the pack and the utility arm may clip the body. Extra
# arguments after the output directory go to the scene viewer. The script passes `--suit-model body`
# itself (the scene viewer defaults to mesh); a later `--suit-model` among the extra arguments
# overrides it.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/mannequin/mannequin_c_motion"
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
    for size in 1280x720 1920x1080; do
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
                --out "$out/${suit}_${size}_${shot}" \
                --suit "$suit" \
                --weapons "$weapons" \
                --camera side \
                --distance 3500 \
                --size "$size" \
                --do "$actions" \
                --at "$at" \
                --suit-model body \
                "$@"
        done
    done
done
