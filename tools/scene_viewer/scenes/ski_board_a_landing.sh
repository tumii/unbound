#!/usr/bin/env bash
# PLAN-ski-board-visuals, criterion 16 (the lens and the landing crouch): each suit falls from the
# air spawn over the open drop map (`--map drop --spawn air --spawn-xy 60000,0`, about 10 m up)
# with the ski key held from 0 ms, at 1280x720 and 1920x1080, from the side and from the top.
# Output: <out>/<suit>_<size>_<camera>/.
# - falling (1280, 1355, 1390 ms: roughly 2 m, 1 m and 0.5 m above the floor). Correct: at about
#   2 m the body still has its flight pose; at about 1 m and below it has already dropped into
#   the ski crouch (knees bent, pelvis, chest and head lower) before touching down. Wrong: no
#   crouch until after touchdown, or a crouch already at 2 m.
# - touchdown (1430 ms) and gliding omni (1900 ms). Correct: a thin translucent lens between the
#   soles and the floor, round, its top at the soles and its bottom just above the floor; the
#   soles visible on top of it. Wrong: the soles sunk into a bowl ("ankle-deep"), the lens
#   floating a hand above the floor, opaque, or so thin it vanishes edge-on in the side view.
# - gliding with `move:f` from 2000 ms (2600, 3000 ms). Correct: the lens is a long board (three
#   suit radii along the heading, one across), still between the soles and the floor.
# Shift times if the landing is not reached at these times (the fall time depends on the spawn
# height). Extra arguments after the output directory go to the scene viewer. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/ski_board_a_landing}"
shift || true
for suit in light medium heavy; do
    for size in 1280x720 1920x1080; do
        for camera in side top; do
            bazel-bin/tools/scene_viewer/scene_viewer \
                --out "$out/${suit}_${size}_${camera}" \
                --suit "$suit" \
                --camera "$camera" \
                --distance 3500 \
                --size "$size" \
                --map drop \
                --spawn air \
                --spawn-xy 60000,0 \
                --do "ski:3200@0,move:f:1200@2000" \
                --at 1280,1355,1390,1430,1900,2600,3000 \
                "$@"
        done
    done
done
