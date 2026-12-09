#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# First person: each suit in first person holding its small gun (chaingun_s, switch:2) at 1280x720
# and 1920x1080, once with `--suit-model mesh` and once with `--suit-model body`. Output:
# <out>/<model>_<suit>_<size>_<pose>/. Poses:
# - level: a level look, shot at 400 ms.
# - look_down: the look lowered to -60 degrees at 500 ms, shots at 450 and 900 ms: the forearms,
#   hands and the ground under the feet in view.
# Correct (mesh): the forearms, hands, wrist laser box and gun lit like the third-person suit
# (a lit and a shaded side, a soft highlight on the gun and the hand plates, none on the
# undersuit); no dark disc on the ground under the own body in the look_down shot.
# Correct (body): the unshaded picture. Wrong: a hand or the gun flat beside the forearm, a white
# glare, a disc under the own body. Extra arguments after the output directory go to the scene
# viewer. Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/suit_shading_c_first_person"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
V=bazel-bin/tools/scene_viewer/scene_viewer

for model in mesh body; do
    for suit in light medium heavy; do
        if [[ "$suit" == light ]]; then
            weapons="sword,pistol,chaingun_s,none,none,none"
        else
            weapons="sword,pistol,chaingun_s,chaingun_m,none,none"
        fi
        for size in 1280x720 1920x1080; do
            base="$out/${model}_${suit}_${size}"
            "$V" \
                --out "${base}_level" \
                --suit "$suit" --weapons "$weapons" --camera first --size "$size" \
                --suit-model "$model" \
                --do "switch:2@0" \
                --at 400 \
                "$@"
            "$V" \
                --out "${base}_look_down" \
                --suit "$suit" --weapons "$weapons" --camera first --size "$size" \
                --suit-model "$model" \
                --do "switch:2@0,look:0,-60@500" \
                --at 450,900 \
                "$@"
        done
    done
done
