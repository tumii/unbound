#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The `--map ubd_rabbit_hole` map from world cameras: the whole 600 m bowl from the south, the long
# central hill from the north apron, the east trench mouth of the W-E tunnel, the cavern with its
# flag stand, the brown floor of the W-E tunnel, the NE cross trench, the NE skate bowl sunk in its
# pit, the floating wall over the north pad, and the NE orb inside the bounds.
# The suit is spawned in the SE corner, out of every frame. Correct: green terrain with bright green
# grid and brown height lines under a blue sky; a smooth hill without dark stepped lines along the
# tunnels; brown main trench walls and brown tunnel and cavern floors and ceilings, a blue NE cross
# trench with a blue tunnel floor matching the blue NE orb; a round cavern with a smooth bowl floor
# and a ragged top; the skate bowl's lips and table flush with the ground around it; the wall
# floating 25 m above the north pad. Wrong: z-fighting on open ground, dark bands along the tunnel
# lines on the hill, paint on the hilltop, a gap where a trench wall meets the hill, a bowl standing
# above the ground or a pit wall showing, structures floating or buried. Run `bazel build
# //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/map_c_rabbit_hole}"

shoot() {
    local name="$1" camera_at="$2" look_at="$3"
    bazel-bin/tools/scene_viewer/scene_viewer \
        --out "$out/$name" \
        --map ubd_rabbit_hole \
        --suit medium \
        --spawn-xy 280000,-280000,0 \
        --camera free \
        --camera-frame world \
        --camera-at "$camera_at" \
        --look-at "$look_at" \
        --size 1280x720 \
        --at 500
}

shoot overview "0,-380000,182000" "0,0,11000"
shoot hill_north "0,70000,25000" "0,0,20000"
shoot east_mouth "130000,0,5000" "80000,0,1000"
shoot cavern "-9000,0,-4000" "0,0,-8000"
shoot tunnel_floor "40000,0,-1000" "70000,0,-2000"
shoot ne_cross_trench "50000,70000,5000" "50000,25000,1000"
shoot skate_ne "115000,62000,14000" "95000,41000,-1000"
shoot wall_north "0,50000,13000" "0,88000,31000"
shoot ne_orb "200000,200000,80000" "255000,255000,90000"
