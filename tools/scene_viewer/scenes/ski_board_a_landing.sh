#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The lens and the landing crouch: each suit falls from the air spawn over the open drop map (`--map
# drop --spawn air --spawn-xy 60000,0`, about 10 m above the floor there) with the ski key held from
# 0 ms, at 1280x720 and 1920x1080, from the side and from the top.
# Output: <out>/<suit>_<size>_<camera>/, <out>/<suit>_<size>_edge_on/ and
# <out>/<suit>_<size>_edge_on_flat/. Checked with `scene_trace` (its agent lines carry skiing,
# ski_locked, ski_lock_assisting, ski_preparing and the ski axis): the medium touches down at about
# 1400 ms and skis from then to about 2850 ms; from about 2850 ms it is off the floor (skiing 0,
# ski_preparing on and off), so at 3000 ms its lens is fading out (the hold), not cut, and comes
# back at about 3200 ms.
# - falling (1280, 1350, 1360, 1390 ms: roughly 2 m, 1.2 m, 1 m and 0.5 m above the floor). Correct: at about
#   2 m the body still has its flight pose; at about 1 m and below it has already dropped into
#   the ski crouch (knees bent, pelvis, chest and head lower) before touching down. Wrong: no
#   crouch until after touchdown, or a crouch already at 2 m.
# - touchdown (1430 ms) and gliding omni (1900 ms). Correct: a thin translucent lens between the
#   soles and the floor, round, its top at the soles and its bottom just above the floor; the
#   soles visible on top of it. Wrong: the soles sunk into a bowl ("ankle-deep"), the lens
#   floating a hand above the floor, opaque, or so thin it vanishes edge-on in the side view.
# - gliding with `move:f` from 2000 ms: 2100 ms and every tick from 2140 to 2200 ms on the open
#   slope (the step check: the board's size changes smoothly from tick to tick, never jumps), 2600
#   and 3000 ms in the trough beyond. Correct: the lens is a long board (three suit radii along the
#   heading, one across), still between the soles and the floor. In the trough the full board is
#   lifted, smoothly, until its rim clears the rising ground, and the feet stay on it with the knees
#   bent deeper (the lift needed there is about 100 to 170 mm, under every suit's knee range).
#   Wrong: the lens cut by the trough walls, feet hovering over the board or sunk into it. At 3000
#   ms the suit is airborne (see above): a fading lens is correct.
# - edge_on (a far side camera, `--camera side --distance 9000 --fov 45`, the whole suit and the
#   floor in frame, the view nearly level with the floor) at 1430 and 1900 ms, and edge_on_flat
#   (the same camera on the flat fixture plane, standing on skis from 0 ms) at 500 and 1000 ms. Correct: the omni lens reads as a thin
#   bright sliver between the soles and the floor. Wrong: it vanishes edge-on.
# Shift times if the landing is not reached at these times (the fall time depends on the spawn
# height). Extra arguments after the output directory go to the scene viewer. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/ski_board_a_landing"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
for suit in light medium heavy; do
    for size in 1280x720 1920x1080; do
        for camera in side top; do
            bazel-bin/tools/scene_viewer/scene_viewer \
                --out "$out/${suit}_${size}_${camera}" \
                --suit "$suit" \
                --camera "$camera" \
                --distance 3500 \
                --size "$size" \
                --map ubd_drop \
                --spawn air \
                --spawn-xy 60000,0 \
                --do "ski:3200@0,move:f:1200@2000" \
                --at 1280,1350,1360,1390,1430,1900,2100,2140,2150,2160,2170,2180,2190,2200,2600,3000 \
                "$@"
        done
        bazel-bin/tools/scene_viewer/scene_viewer \
            --out "$out/${suit}_${size}_edge_on" \
            --suit "$suit" \
            --camera side \
            --distance 9000 \
            --fov 45 \
            --size "$size" \
            --map ubd_drop \
            --spawn air \
            --spawn-xy 60000,0 \
            --do "ski:3200@0" \
            --at 1430,1900 \
            "$@"
        bazel-bin/tools/scene_viewer/scene_viewer \
            --out "$out/${suit}_${size}_edge_on_flat" \
            --suit "$suit" \
            --camera side \
            --distance 9000 \
            --fov 45 \
            --size "$size" \
            --do "ski:1200@0" \
            --at 500,1000 \
            "$@"
    done
done
