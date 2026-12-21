#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The seat carry: the glutes follow the thighs. Per suit (light, medium, heavy) x gender (female,
# male) x model (`mesh` with armour on, `body`), MERC (`--ego-team 0`); plus one CORE heavy female
# row in `mesh` (`--ego-team 1`) for the translucent dome shell. 1280x720. Output:
# <out>/<suit>_<gender>_<model>_<shot>/ (the CORE row's model is `mesh_core`).
# - flat_forward_back, flat_forward_side (back and side views): jet and forward over the open drop
#   map, sampled at 400 ms. Correct: the legs trail behind and the cheeks turn with them; the fold
#   under each cheek stays on the back of its thigh, the lower back stays where it is.
# - ski (side view): skiing on flat ground, sampled at 900 ms. Correct: the cheeks stretch over the
#   backs of the bent thighs, with no gap between cheek and thigh.
# - rest (back view): standing on flat ground at 100 ms. Correct: identical to the rest look
#   without the carry.
# - fall_rear (free camera behind and above): falling forward with no jet over the drop map,
#   sampled at 400 and 800 ms. Correct: the legs trail and each cheek sits on its thigh's back.
#   Wrong: a cheek standing off behind a trailing leg.
# - fly_below (free camera below and behind): jet and forward over the drop map, sampled at 400
#   ms. Correct: from below, each cheek's fold rides the back of its swung thigh, no gap between
#   them. Wrong: a cheek hanging below the pelvis away from the thigh.
# Wrong in every shot: a cheek hanging behind a thigh that has swung away; a tear or a crack along
# the midline or across the lower back; a cheek pushed through the pack or the stowed gun; the
# skin pattern sliding over the cheek; a cheek pulled flat to a ridge at the crouch. Extra
# arguments after the output directory go to the scene viewer. Run `bazel build
# //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/seat_carry_a_poses"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
shot() {
    local dir="$1" camera="$2"
    shift 2
    bazel-bin/tools/scene_viewer/scene_viewer \
        --out "$out/$dir" \
        --camera "$camera" \
        --distance 3500 \
        --size 1280x720 \
        "$@"
}
row() {
    local suit="$1" gender="$2" label="$3"
    shift 3
    local base=(--suit "$suit" --gender "$gender" "$@")
    local prefix="${suit}_${gender}_${label}"
    shot "${prefix}_flat_forward_back" back "${base[@]}" \
        --map ubd_drop --spawn air --spawn-xy 60000,0 \
        --do "jet:1500@0,move:f:1500@0" --at 400 "${extra[@]}"
    shot "${prefix}_flat_forward_side" side "${base[@]}" \
        --map ubd_drop --spawn air --spawn-xy 60000,0 \
        --do "jet:1500@0,move:f:1500@0" --at 400 "${extra[@]}"
    shot "${prefix}_ski" side "${base[@]}" --map flat --do "ski:1000@200" --at 900 "${extra[@]}"
    shot "${prefix}_fall_rear" free "${base[@]}" \
        --map ubd_drop --spawn air --spawn-xy 60000,0 \
        --do "move:f:1500@0" --camera-at 700,-2200,1900 --look-at 0,0,950 --at 400,800 \
        "${extra[@]}"
    shot "${prefix}_fly_below" free "${base[@]}" \
        --map ubd_drop --spawn air --spawn-xy 60000,0 \
        --do "jet:1500@0,move:f:1500@0" --camera-at 0,-1600,600 --look-at 0,0,950 --at 400 \
        "${extra[@]}"
    shot "${prefix}_rest" back "${base[@]}" --map flat --at 100 "${extra[@]}"
}
extra=("$@")
for suit in light medium heavy; do
    for gender in female male; do
        row "$suit" "$gender" mesh --ego-team 0 --suit-model mesh --mesh-armor on
        row "$suit" "$gender" body --ego-team 0 --suit-model body
    done
done
row heavy female mesh_core --ego-team 1 --suit-model mesh --mesh-armor on
