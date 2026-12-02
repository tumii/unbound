#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The tutorial map's SW building, whose roof box carves the site so the ground keeps its height up
# to the north and east walls, from four world cameras at the walls' highest border samples
# (x = -98 m on the north wall, y = -154 m on the east wall). north_outside and east_outside:
# the ground runs into the wall at its own height in a clean line, no flicker band, no slit of
# sky, no strip of dirt standing clear of the wall (the steep belt bank along the north wall is
# the natural ground). hall_north_inside and hall_east_inside: one flat floor to the wall, no dirt
# wedge at the wall's foot, no seam or colour change in the last metre. Run
# `bazel build //tools/scene_viewer //maps:all` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/map_f_tutorial_sw_walls}"

shoot() {
    bazel-bin/tools/scene_viewer/scene_viewer \
        --out "$out/$1" \
        --map bazel-bin/maps/ubd_tutorial.ubdmap \
        --suit medium \
        --camera free \
        --camera-frame world \
        --camera-at "$2" \
        --look-at "$3" \
        --size 1280x720 \
        --at 100
}

# ISSUE 26-11-14-01 this camera sits below the belt; the wall is not in frame
shoot north_outside -90000,-10000,16000 -98000,-18000,2000
shoot east_outside 8000,-146000,7000 -4000,-154000,2500
shoot hall_north_inside -90000,-22000,2500 -98000,-19000,1000
shoot hall_east_inside -8000,-146000,2500 -5000,-154000,1000
