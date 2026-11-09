#!/usr/bin/env bash
# The `--map rabbit_hole` map from world cameras: the whole bowl from the south, the east trench
# mouth of the W-E tunnel (head-on and oblique), the east mouth's north corner close up, the cavern
# with its flag stand and looking up the shaft, the NE cross trench (head-on and oblique), the
# halfpipe square on the south pad, the floating wall on the north pad, the NW orb, and the SE play-
# bounds corner from above.
# The suit is spawned in the SE corner, out of every frame but bounds_corner: there it is visible on
# purpose, since the bounds grid fades in only near the suit. Correct: green terrain with bright
# green grid and brown height lines under a blue sky; brown main trench walls, a blue NE cross
# trench matching the blue NE orb, yellow play-bounds wall; a round cavern with a smooth bowl floor
# and a ragged top; grey structures seated on the pads and the wall floating 25 m above the north
# pad. Wrong: z-fighting on open ground, a gap where a trench wall meets the hill, a hole or missing
# wall wedge at a mouth corner, structures floating or buried. Run `bazel build
# //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/map_c_rabbit_hole}"

shoot() {
    local name="$1" camera_at="$2" look_at="$3"
    bazel-bin/tools/scene_viewer/scene_viewer \
        --out "$out/$name" \
        --map rabbit_hole \
        --suit medium \
        --spawn-xy 140000,-140000,0 \
        --camera free \
        --camera-frame world \
        --camera-at "$camera_at" \
        --look-at "$look_at" \
        --size 1280x720 \
        --at 500
}

shoot overview "0,-190000,91000" "0,0,11000"
shoot east_mouth "70000,0,5000" "40000,0,1000"
shoot east_mouth_oblique "62000,18000,15000" "40000,0,1000"
shoot east_mouth_corner "54000,9000,4000" "50000,5000,1000"
shoot cavern "-9000,0,-4000" "0,0,-8000"
shoot cavern_up "0,-6000,-6000" "0,2000,6000"
shoot ne_cross_trench "25000,40000,5000" "25000,14000,1000"
shoot ne_cross_oblique "40000,36000,13000" "25000,20000,1000"
shoot halfpipe_square "22000,-44000,13000" "0,-65000,4000"
shoot wall "0,30000,13000" "0,65000,31000"
shoot nw_orb "0,0,46000" "-155560,155560,61000"
shoot bounds_corner "115000,-115000,70000" "145000,-148000,45000"
