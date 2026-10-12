#!/usr/bin/env bash
# The heavy's left hand letting go across the upper edge of its steady interval
# (k_steady_pitch_intervals), mid detail (--suit-model body), 1280x720, from the side: the chaingun
# M (alone in slot 1, interval -40..25), pitches 17 to 33 in 2-degree steps; and the thumper on
# the small carrier (slot 2 behind a pistol in slot 1, interval -30..20), pitches 12 to 28. Switch
# at 0, look to <p> at 0, shot at 300. Output: <out>/<gun>/pitch<p>/side/.
# Correct: inside the interval, 5 degrees or more from its edge, the left hand steadies under the
# fore-end; over the 5 degrees at the edge it moves smoothly to the resting pose, a few
# centimetres per step; at and beyond the edge it rests at the side.
# Wrong: the hand jumping between the gun and the side from one step to the next; the hand passing
# through the gun on its way.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-generated/sv/held-arm-reach/held_b_steady_release}"
shift || true
V=bazel-bin/tools/scene_viewer/scene_viewer

for pitch in 17 19 21 23 25 27 29 31 33; do
    "$V" --out "$out/chaingun_m/pitch$pitch/side" --suit heavy --suit-model body \
        --weapons "melee,chaingun_m" --camera side --do "switch:1@0,look:0,$pitch@0" --at 300 \
        --size 1280x720 "$@"
done
for pitch in 12 14 16 18 20 22 24 26 28; do
    "$V" --out "$out/thumper/pitch$pitch/side" --suit heavy --suit-model body \
        --weapons "melee,pistol,thumper" --camera side --do "switch:2@0,look:0,$pitch@0" \
        --at 300 --size 1280x720 "$@"
done
