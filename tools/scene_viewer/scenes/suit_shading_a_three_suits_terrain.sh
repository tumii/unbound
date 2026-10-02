#!/usr/bin/env bash
# PLAN-suit-shading, criteria 1, 4, 5, 6, 7, 8 and 10 (standing): the three suits side by side --
# light (agent 1, 2.5 m to the suits' left), medium (the ego, centre) and heavy (agent 2, 2.5 m to
# the suits' right), all standing and facing +x -- on light terrain (the flat snow of
# katabatic_ta at x = -388 m, y = 0) and on dark terrain (drop's dark blue ground at x = -150 m,
# y = 0), shot from the front, the side and the back (the side shot offsets the suits along x
# instead, 2.5 m ahead and behind, since the side camera looks along y) at 9 m, plus a front shot
# at 50 m on the dark terrain (`far`, criterion 8), at 1280x720 and 1920x1080, once with
# `--suit-model mesh` and once with `--suit-model body`.
# Output: <out>/<model>_<terrain>_<size>/<camera>/.
# Correct (mesh): each suit has a lit side toward the light and a clearly darker shaded side, its
# upward faces lighter than its downward ones; the pack, visor and plates carry a soft highlight
# that sits elsewhere in the front, side and back shots, the dark undersuit none; hands, weapons,
# the utility arm and grippers lit like the body; no part glowing white or blooming except the
# emissive seams; a dark, soft disc on the ground under each suit's feet. At 50 m the shaded side
# still reads against the dark ground and the team or player colour is recognisable.
# Correct (body): exactly the picture of before PLAN-suit-shading (render the same script on main
# to compare), no disc under the feet.
# Wrong: a part of a suit flat beside the rest, a highlight on the undersuit, a white glare, a
# disc floating above or hidden in the ground, a disc with body.
# Extra arguments after the output directory go to the scene viewer. Run
# `bazel build //tools/scene_viewer //maps:all` first; this only runs the already-built binaries.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/suit_shading_a_three_suits_terrain}"
shift || true
V=bazel-bin/tools/scene_viewer/scene_viewer

for model in mesh body; do
    for terrain in light dark; do
        if [ "$terrain" = light ]; then
            map=katabatic_ta
            x=-388000
        else
            map=drop
            x=-150000
        fi
        for size in 1280x720 1920x1080; do
            for camera in front side back far; do
                light_at="x=$x,y=2500"
                heavy_at="x=$x,y=-2500"
                if [ "$camera" = side ]; then
                    light_at="x=$((x + 2500)),y=0"
                    heavy_at="x=$((x - 2500)),y=0"
                fi
                view="$camera"
                distance=9000
                if [ "$camera" = far ]; then
                    [ "$terrain" = dark ] || continue
                    view=front
                    distance=50000
                fi
                "$V" \
                    --out "$out/${model}_${terrain}_${size}/$camera" \
                    --map "$map" \
                    --spawn-xy "$x,0" \
                    --suit medium \
                    --agent "suit=light,$light_at" \
                    --agent "suit=heavy,$heavy_at" \
                    --camera "$view" \
                    --distance "$distance" \
                    --size "$size" \
                    --suit-model "$model" \
                    --at 100 \
                    "$@"
            done
        done
    done
done
