#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The female bodies -- light (agent 1, 2.5 m to the suits' left), medium (the ego, centre) and heavy
# (agent 2, 2.5 m to the suits' right), all `gender=female` and on team 0 (MERC; CORE's grown skin
# replaces the undersuit and hides the female forms), standing, facing +x, no gun (each carries the
# strapped melee weapon only), shot from the front, the side and the back (the side shot offsets
# them along x), at 1280x720, once as the undersuit (`--suit-model mesh --mesh-armor off`) and once
# as the mannequin (`--suit-model body`). Output: <out>/<camera>_<undersuit|body>_1280x720/.
# Correct: on all three suits, breasts on the chest that read clearly from the front and the side;
# a narrower waist; round glutes, longer below than above, ending just inside the pack's rear face
# from the side; a slight hip flare from the front; arms and legs visibly slimmer than
# anatomy_a_undersuit.sh's; the same height. In `body`, the same forms on the mannequin. Wrong: a
# form that floats off the body, a ledge where it joins, a breast that overlaps the arm at rest, or
# glutes past the pack from the side. Extra arguments after the output directory go to the scene
# viewer. Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/female/female_a_bodies"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
for camera in front side back; do
    light_at="y=2500"
    heavy_at="y=-2500"
    if [ "$camera" = side ]; then
        light_at="x=2500"
        heavy_at="x=-2500"
    fi
    for model in undersuit body; do
        if [ "$model" = undersuit ]; then
            model_args=(--suit-model mesh --mesh-armor off)
        else
            model_args=(--suit-model body)
        fi
        bazel-bin/tools/scene_viewer/scene_viewer \
            --out "$out/${camera}_${model}_1280x720" \
            --map flat \
            --suit medium \
            --ego-team 0 \
            --gender female \
            --agent "suit=light,gender=female,weapons=sword;none;none;none;none;none,$light_at" \
            --agent "suit=heavy,gender=female,weapons=sword;none;none;none;none;none,$heavy_at" \
            --weapons sword,none,none,none,none,none \
            --camera "$camera" \
            --distance 9000 \
            --size 1280x720 \
            --at 100 \
            "${model_args[@]}" \
            "$@"
    done
done
