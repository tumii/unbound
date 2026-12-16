#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The body leans toward the held move key: each suit with its default weapons, at 1280x720.
# Output: <out>/<suit>_<shot>/.
# - ski_right (back view): the ski key from 200 ms, right from 600 ms, sampled at 500 and 1400 ms.
#   Correct: at 500 ms upright in the crouch; at 1400 ms tilted about 10 degrees to the suit's right
#   (picture right), the feet slid to the left on the board, the right knee bent deeper than the
#   left, the body lower than at 500 ms, the gun outside the body. Wrong: feet sinking into or
#   floating above the board; the head swinging out beside the board.
# - ski_forward (side view): the ski key from 200 ms, forward from 600 ms, sampled at 1400 ms.
#   Correct: tilted about 10 degrees forward, the feet behind the hips on the board.
# - ski_back (side view): the ski key from 200 ms, back from 600 ms, sampled at 1400 ms. Correct: a
#   slight backward tilt (about 4 degrees).
# - ski_right_first (first person): as ski_right, sampled at 1400 ms. Correct: a level horizon; no
#   helmet or jaw edge in the picture.
# - hover_left (front view): spawned in the air over the open drop map (`--map ubd_drop --spawn air
#   --spawn-xy 60000,0`, clear of any wall), jet and left from 0 ms, sampled at 300 ms. Correct:
#   rolled 10 to 15 degrees toward the suit's left (picture right), the legs out to its right
#   along the flame. Wrong: no lean before the suit moves.
# - fly_brake (side view): in the air as hover_left, jet from 0 ms, forward from 0 to 1200 ms, back
#   from 1200 ms, sampled at 1100 and 1900 ms. Correct: at 1100 ms leaning well forward; at 1900 ms
#   close to upright while still moving forward.
# Wrong in every shot: a gun inside the body; the hands off the gun. Extra arguments after the
# output directory go to the scene viewer. Run `bazel build //tools/scene_viewer` first; this only
# runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/steer_lean_a_ski_and_flight"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
shot() {
    local suit="$1" name="$2" camera="$3" script="$4" at="$5"
    shift 5
    bazel-bin/tools/scene_viewer/scene_viewer \
        --out "$out/${suit}_${name}" \
        --suit "$suit" \
        --camera "$camera" \
        --distance 3500 \
        --size 1280x720 \
        --do "$script" \
        --at "$at" \
        "$@"
}
air=(--map ubd_drop --spawn air --spawn-xy 60000,0)
for suit in light medium heavy; do
    shot "$suit" ski_right back "ski:1600@200,move:r:1100@600" 500,1400 "$@"
    shot "$suit" ski_forward side "ski:1600@200,move:f:1100@600" 1400 "$@"
    shot "$suit" ski_back side "ski:1600@200,move:b:1100@600" 1400 "$@"
    shot "$suit" ski_right_first first "ski:1600@200,move:r:1100@600" 1400 "$@"
    shot "$suit" hover_left front "jet:1500@0,move:l:1500@0" 300 "${air[@]}" "$@"
    shot "$suit" fly_brake side "jet:2000@0,move:f:1200@0,move:b:800@1200" 1100,1900 "${air[@]}" "$@"
done
