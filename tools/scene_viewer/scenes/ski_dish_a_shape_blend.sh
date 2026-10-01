#!/usr/bin/env bash
# PLAN-ski-dish-and-disc-glow, criteria 1-2 and 4 (3D): a light skiing on the flat floor, seen
# from above (the dish ellipse in plan) and from the side, at 1280x720 and 1920x1080.
# Timeline: ski held from 100 ms to 2000 ms (omnidirectional: round dish); a forward move from
# 600 ms to 1600 ms makes it directional (long ellipse along the heading); a 90 degree yaw at
# 1100 ms swings the steer axis; releasing the move at 1600 ms rounds the dish out again;
# releasing ski at 2000 ms fades it.
# Correct: the first skiing frame (110) already shows the full round dish; after each switch
# (600, 1100, 1600) the dish passes through intermediate shapes/angles over several frames and
# has settled about 150 ms later; no dish by 2160. Wrong: a one-frame snap at a switch, a dish
# growing from nothing at 110, or a lag of several hundred ms. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/ski_dish_a_shape_blend}"
shift || true
shots="110,500,600,610,620,640,660,700,760,1100,1110,1120,1140,1160,1200,1260,1600,1610,1620"
shots="${shots},1640,1660,1700,1760,2000,2100,2160"
for camera in top side; do
    for size in 1280x720 1920x1080; do
        bazel-bin/tools/scene_viewer/scene_viewer \
            --out "$out/${camera}_${size}" \
            --suit light \
            --camera "$camera" \
            --distance 4000 \
            --size "$size" \
            --do "ski:1900@100,move:f:1000@600,look:90,0@1100" \
            --at "$shots" \
            "$@"
    done
done
