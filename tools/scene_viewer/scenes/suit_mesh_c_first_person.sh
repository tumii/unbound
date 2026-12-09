#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# First person at 1280x720 and 1920x1080, each suit holding its small gun (chaingun_s, switch:2),
# once with `--suit-model mesh` and once with `--suit-model body` (the primitive body). Output:
# <out>/<model>_<suit>_<size>_<pose>/. Poses:
# - level: the small gun at a level look, shot at 400 ms (the forearms may lie outside the frame
#   here, so it can equal body).
# - look_down: the same, the look lowered to -60 degrees at 500 ms, shots at 450 (level, before the
#   change) and 900 ms: the forearms and hands come into view below the gun.
# - melee: the melee weapon (switch:0) at a level look, shots at 400 and 800 ms: the right forearm
#   holding the blade in view.
# Correct (mesh): the forearms are smooth tapering tubes in the dark undersuit tone, the wrist ball
# and the hand attached at the wrist, the right hand on the grip, the wrist laser box on the back
# of the left hand -- the same placement as with body. Wrong: a forearm detached from its hand, a
# forearm lit from inside, an arm in the view that body does not show. Extra arguments after the
# output directory go to the scene viewer. Run `bazel build //tools/scene_viewer` first; this only
# runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/suit_mesh_c_first_person"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
for model in mesh body; do
    for suit in light medium heavy; do
        if [[ "$suit" == light ]]; then
            weapons="sword,pistol,chaingun_s,none,none,none"
        else
            weapons="sword,pistol,chaingun_s,chaingun_m,none,none"
        fi
        for size in 1280x720 1920x1080; do
            base="$out/${model}_${suit}_${size}"
            bazel-bin/tools/scene_viewer/scene_viewer \
                --out "${base}_level" \
                --suit "$suit" --weapons "$weapons" --camera first --size "$size" \
                --suit-model "$model" \
                --do "switch:2@0" \
                --at 400 \
                "$@"
            bazel-bin/tools/scene_viewer/scene_viewer \
                --out "${base}_look_down" \
                --suit "$suit" --weapons "$weapons" --camera first --size "$size" \
                --suit-model "$model" \
                --do "switch:2@0,look:0,-60@500" \
                --at 450,900 \
                "$@"
            bazel-bin/tools/scene_viewer/scene_viewer \
                --out "${base}_melee" \
                --suit "$suit" --weapons "$weapons" --camera first --size "$size" \
                --suit-model "$model" \
                --do "switch:0@0" \
                --at 400,800 \
                "$@"
        done
    done
done
