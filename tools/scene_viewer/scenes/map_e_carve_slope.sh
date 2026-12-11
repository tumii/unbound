#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The carve_slope map, whose house, tower, ball and ramp each carve their own site out of a plane
# sloping up toward +x, from four world cameras: outside uphill looking at the house's buried east
# wall, inside the house looking east along its floor (the suit spawned at the west spawn zone, out
# of frame), from above, and the ramp (south-east) from the downhill side. Correct: no terrain
# inside the house; the floor flat east of the house's middle; the dirt wall inside the house (west
# half) ends at the terrain line; no flicker bands along the outer walls where terrain meets them;
# the ramp's high end a vertical face standing clear of the slope, its foot on the terrain all
# along (no gap under it), its top running back uphill into the slope, with no pit or dirt wall
# beside it and no terrain through its top. Run `bazel build //tools/scene_viewer //maps:all`
# first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/map_e_carve_slope}"

shoot() {
    bazel-bin/tools/scene_viewer/scene_viewer \
        --out "$out/$1" \
        --map bazel-bin/maps/ubdev_carve_slope.map.ubd \
        --suit medium \
        --camera free \
        --camera-frame world \
        --camera-at "$2" \
        --look-at "$3" \
        --size 1280x720 \
        --at 100 \
        "${@:4}"
}

shoot outside_uphill 14000,-9000,7000 0,0,1000
# ISSUE 26-11-14-02 tone step across the floor unexplained
shoot inside_east -2500,0,1000 3500,0,500 --spawn-xy -25000,0
shoot above -1000,-1000,22000 0,0,0
shoot kicker_downhill 7000,-31000,9000 19000,-18000,5000
