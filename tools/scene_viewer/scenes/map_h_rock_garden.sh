#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Unstructured terrain on `--map ubdev_rock_garden`, seen from world cameras: the capsule rocks, the
# half-buried dome, the trilithon ring, the cliff and the crystal in its west face. The suit is
# spawned out of every frame.
#   rocks_wide        the three western rocks (upright, lying, leaning)
#   rock_lying_close  the lying rock's ends and where it meets the ground
#   dome              the half-buried dome and its ground line
#   henge             the ring of trilithons round the altar
#   henge_close       one trilithon, the lintel on its uprights
#   cliff_wide        the cliff's west face with the crystal
#   crystal_close     the crystal, its glow and its light on the cliff and the ground
#   cliff_top         the cliff's walkable top
#   cliff_bend        the cliff from the east at its third point, the inside of the bend there
#   crystal_side      the crystal from the south along the cliff face, its facets side-on
#   foot_low          the foot of a trilithon upright from 25 cm above the ground
#   altar_low         the altar's long side from 40 cm above the ground
# Correct: every feature reads as weathered stone, not as a capsule or a box: a few centimetres of
# relief, soft block joints and edges, mottled tone, horizontal beds on the cliff's faces, no grid
# lines and no crease outlines; the crystal is a faceted cyan prism with a bloom halo and tints the
# cliff face and the ground under it cyan, fading within a few metres. Wrong: stair-steps or
# serrated edges from the mesh cells, a hole or crack, a grid on a rock, a crystal that is one
# flat blob or throws no light, colours far from the authored fills, a rock floating over or sunk
# into the ground it stands on, a chamfer or a gap under the foot of an upright or the altar.
# Run `bazel build //tools/scene_viewer //maps:ubdev_rock_garden_ubdmap && cp -f
# bazel-bin/maps/ubdev_rock_garden.ubdmap maps/` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/map_h_rock_garden}"

shoot() {
    local name="$1" camera_at="$2" look_at="$3"
    bazel-bin/tools/scene_viewer/scene_viewer \
        --out "$out/$name" \
        --map ubdev_rock_garden \
        --suit medium \
        --spawn-xy 0,-35000,300 \
        --camera free \
        --camera-frame world \
        --camera-at "$camera_at" \
        --look-at "$look_at" \
        --size 1280x720 \
        --at 500
}

shoot rocks_wide "-38000,-2000,6000" "-40000,10000,1500"
shoot rock_lying_close "-35000,9000,2200" "-35000,15000,800"
shoot dome "-24000,-26000,4000" "-30000,-20000,500"
shoot henge "0,-16000,4000" "0,0,2000"
shoot henge_close "2500,-9500,1800" "0,-7000,2500"
shoot cliff_wide "10000,0,8000" "37000,5000,6000"
shoot crystal_close "30500,4500,7000" "33800,4700,6800"
shoot cliff_top "33000,-20000,16000" "37000,0,12000"
shoot cliff_bend "47000,14000,8000" "38500,15000,6000"
shoot crystal_side "33000,-1500,5500" "33800,4700,6800"
shoot foot_low "-1300,5200,250" "-1300,6650,100"
shoot altar_low "0,-2600,400" "0,-600,200"
