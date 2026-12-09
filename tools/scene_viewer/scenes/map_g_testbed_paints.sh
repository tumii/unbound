#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The testbed map's three terrain paints, one per layer, each from a world camera at 1280x720.
# Output: <out>/top, <out>/floor and <out>/ceiling.
# - top: from high above the south, the red circle (r 6 m) on the slab top north-east of the centre.
# - floor: inside the cavern looking south, the brown polygon on the floor with its round northern
#   bulge (a semicircle, apex 2 m north of the origin).
# - ceiling: inside the cavern looking up and north, the blue circle (r 3 m) on the ceiling.
# Correct: each paint's rim is smooth and round where it is an arc, about one pixel soft, never
# stair-stepped; each paint's grid lines take that paint's darker colour exactly inside it; the
# height lines run on across the paint unchanged; region walls keep their own colours. Wrong: a
# polygonal or jagged circle; a blurred rim wider than a pixel; a blue disc inside the red circle in
# top (a ceiling paint on the slab top, so layer selection is broken); a paint missing or on the
# wrong surface; a tinted region wall. Run `bazel build //tools/scene_viewer //maps:all` first; this
# only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-generated/sv/map_g_testbed_paints}"

shot() {
    bazel-bin/tools/scene_viewer/scene_viewer \
        --out "$out/$1" \
        --map bazel-bin/maps/ubdev_testbed.map.ubd \
        --suit medium \
        --camera free \
        --camera-frame world \
        --camera-at "$2" \
        --look-at "$3" \
        --size 1280x720 \
        --at 100
}

shot top 8000,-14000,22000 8000,8000,6000
shot floor 0,6000,3200 0,-6000,1000
shot ceiling 6000,5000,2500 6000,10000,5800
