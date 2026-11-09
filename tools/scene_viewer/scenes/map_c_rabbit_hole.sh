#!/usr/bin/env bash
# The `--map rabbit_hole` map from world cameras: the whole bowl from the south, the east trench
# mouth of the W-E tunnel, the cavern with its flag stand, the NE cross trench, the halfpipe square
# on the south pad, the floating wall on the north pad, and the NW orb. The suit is spawned out of
# every frame.
# Correct: green terrain with bright green grid and brown height lines under a blue sky; brown main
# trench walls, a blue NE cross trench matching the blue NE orb, yellow play-bounds wall; a round
# cavern with a smooth bowl floor and a ragged top; grey structures seated on the pads and the wall
# floating 25 m above the north pad. Wrong: z-fighting on open ground, a gap where a trench wall
# meets the hill, structures floating or buried. Run `bazel build //tools/scene_viewer` first; this
# only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/map_c_rabbit_hole}"

shoot() {
    local name="$1" camera_at="$2" look_at="$3"
    bazel-bin/tools/scene_viewer/scene_viewer \
        --out "$out/$name" \
        --map rabbit_hole \
        --suit medium \
        --spawn-xy 0,-120000,0 \
        --camera free \
        --camera-frame world \
        --camera-at "$camera_at" \
        --look-at "$look_at" \
        --size 1280x720 \
        --at 500
}

shoot overview "0,-190000,90000" "0,0,10000"
shoot east_mouth "70000,0,4000" "40000,0,0"
shoot cavern "-9000,0,-5000" "0,0,-9000"
shoot ne_cross_trench "25000,40000,4000" "25000,14000,0"
shoot halfpipe_square "22000,-44000,12000" "0,-65000,3000"
shoot wall "0,30000,12000" "0,65000,30000"
shoot nw_orb "0,0,45000" "-155560,155560,60000"
