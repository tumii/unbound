#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# A light gliding on skis over the open drop map (`--map ubd_drop --spawn air --spawn-xy 60000,0`, clear
# of walls), seen from above (the dish ellipse in plan) and from the side, at 1280x720 and
# 1920x1080.
# Timeline: spawned 10 m up, jetting forward 0-900 ms to build speed; ski held from 900 ms to
# 3000 ms, so the light lands on skis and glides on its momentum with no movement key
# (omnidirectional: a round dish); a forward move from 1800 ms to 2600 ms makes the dish
# directional (it stretches along the heading); a 90 degree yaw at 2200 ms swings the steer axis;
# releasing the move at 2600 ms rounds it out again; releasing ski at 3000 ms fades it.
# Shots every 10 ms over the first 100 ms after each switch (1800, 2200, 2600, 3000), all on the
# viewer's 10 ms tick, plus a few during the omni glide (1300-1790).
# Correct: the dish appears at its full round shape on its first frame; after each switch it
# passes through intermediate shapes/angles over several frames and has settled within about
# 150 ms; no dish by 3160. Wrong: a one-frame snap at a switch, a dish growing from nothing, or a
# lag of several hundred ms. If the light is not yet on the ground at 1800 ms, shift the move
# and look times later. Run `bazel build //tools/scene_viewer` first; this only runs the
# already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/ski_dish_a_shape_blend"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
shots="1300,1500,1700,1790"
for start in 1800 2200 2600 3000; do
    for offset in 0 10 20 30 40 50 60 70 80 90 100; do
        shots="${shots},$((start + offset))"
    done
done
shots="${shots},3160"
for camera in top side; do
    for size in 1280x720 1920x1080; do
        bazel-bin/tools/scene_viewer/scene_viewer \
            --out "$out/${camera}_${size}" \
            --suit light \
            --camera "$camera" \
            --distance 4000 \
            --size "$size" \
            --map ubd_drop \
            --spawn air \
            --spawn-xy 60000,0 \
            --do "jet:900@0,move:f:900@0,ski:2100@900,move:f:800@1800,look:90,0@2200" \
            --at "$shots" \
            "$@"
    done
done
