#!/usr/bin/env bash
# PLAN-suit-mesh-pipeline, criteria 6 and 10 (first person): first person at 1280x720 and
# 1920x1080, each suit holding its small gun (switch:2) at 400 ms, once with `--suit-model mesh`
# and once with `--suit-model body` (the view of before the plan). Output:
# <out>/<model>_<suit>_<size>/. Correct (mesh): both forearms are smooth tapering tubes in the dark
# undersuit tone, the wrist ball and the hand attached at the wrist, the right hand on the grip, the
# wrist laser box on the back of the left hand -- the same placement as with body. Wrong: a forearm
# detached from its hand, a forearm lit from inside, an arm in the view that body does not show.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/suit_mesh_c_first_person}"
weapons=melee,pistol,chaingun_s,chaingun_m,none,none
for model in mesh body; do
    for suit in light medium heavy; do
        for size in 1280x720 1920x1080; do
            bazel-bin/tools/scene_viewer/scene_viewer \
                --out "$out/${model}_${suit}_${size}" \
                --suit "$suit" --weapons "$weapons" --camera first --size "$size" \
                --suit-model "$model" \
                --do "switch:2@0" \
                --at 400
        done
    done
done
