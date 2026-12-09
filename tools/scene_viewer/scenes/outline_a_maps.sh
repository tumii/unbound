#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Structure outlines on three classic maps (each authors an outline colour, so the outline draws in
# play): five stills from fixed world cameras, each at 1280x720 and at 1920x1080, shot at 300 ms.
# The outline is one line on every real edge (outer corner, inner corner, silhouette) and none
# where two pieces continue one surface; it is 1 px wide at 720p and 2 px at 1080p.
#
# a_pillars (arx_novena_ta): three round pillars under a lintel, seen from below, their lower
#   parts in front of the aqueduct and their tops in front of the sky.
#   Correct: an unbroken line down both sides of every pillar, against the sky and against the
#   aqueduct alike; a line where a pillar meets its base and the lintel.
#   Wrong: a pillar side without a line, a line that breaks where the background changes, vertical
#   lines on a pillar's face (facet seams).
# b_arcade (arx_novena_ta): the aqueduct arcade seen square on, arches with the piers between
#   them.
#   Correct: one line round each arch's rim; no line where an arch leaves its pier, since the
#   arch's soffit runs on tangentially from the pier's face there; cornice and deck edges lined.
#   Wrong: a line across the springing, diagonal or short stray strokes on the soffits or
#   haunches, a line across a flat face where two blocks stack flush.
# c_trough (arx_novena_ta): the half-pipe trough from above, where a sloped piece joins a level
#   one in the middle of the frame.
#   Correct: no line across the trough at the join; a line along both rims.
#   Wrong: a line or dashes across the trough floor, a dashed rim.
# d_base_plate (katabatic_ta): the south-west corner of the bevelled base plate with the tower
#   blocks standing on it.
#   Correct: a line along the bevel's top edge and down the corner where two bevels meet; a full
#   line where a block stands on the plate; no line across a bevel.
#   Wrong: a seam line across the bevel, a line that stops halfway along a face.
# e_base_tower (dangerous_crossing_ta): the base tower's stacked and tapered blocks.
#   Correct: every block corner and step lined; a flat face that spans blocks stacked flush shows
#   no seam.
#   Wrong: a partial horizontal line on a flat face, a block corner without a line, specks.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/outline_a_maps"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
for shot in \
    a_pillars:arx_novena_ta:-24600,-88500,14000:-24600,-80300,18500 \
    b_arcade:arx_novena_ta:-61440,-36560,34000:-61440,-10560,38000 \
    c_trough:arx_novena_ta:-210000,409600,60500:-226050,409600,49500 \
    d_base_plate:katabatic_ta:-352000,-580000,26000:-330000,-557000,22500 \
    e_base_tower:dangerous_crossing_ta:14000,-292000,100000:54000,-342000,112000; do
    IFS=: read -r label map eye target <<<"$shot"
    for size in 1280x720 1920x1080; do
        bazel-bin/tools/scene_viewer/scene_viewer --out "$out/${label}_${size#*x}" --map "$map" \
            --camera free --camera-frame world --camera-at "$eye" --look-at "$target" \
            --size "$size" --at 300 "$@"
    done
done
