#!/usr/bin/env bash
# The heavy's left hand letting go across an edge of its steady interval (k_steady_pitch_intervals),
# mid detail (--suit-model body), 1280x720, from the side: the largest medium gun (impaler M, alone
# in slot 1, interval 55..89) across its lower edge, pitches 47 to 63 in 2-degree steps; and the
# ball launcher on the small carrier (slot 2 behind a pistol in slot 1, interval -89..-25) across
# its upper edge, pitches -33 to -17. Switch at 0, look to <p> at 0, shot at 300. Output:
# <out>/<gun>/pitch<p>/side/.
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

for pitch in 47 49 51 53 55 57 59 61 63; do
    "$V" --out "$out/impaler_m/pitch$pitch/side" --suit heavy --suit-model body \
        --weapons "melee,impaler_m" --camera side --do "switch:1@0,look:0,$pitch@0" --at 300 \
        --size 1280x720 "$@"
done
for pitch in -33 -31 -29 -27 -25 -23 -21 -19 -17; do
    "$V" --out "$out/ball_launcher/pitch$pitch/side" --suit heavy --suit-model body \
        --weapons "melee,pistol,ball_launcher" --camera side --do "switch:2@0,look:0,$pitch@0" \
        --at 300 --size 1280x720 "$@"
done
