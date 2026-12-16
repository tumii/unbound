#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Legs into the jet plume: each suit with its default weapons, spawned in the air over the open drop
# map (`--map ubd_drop --spawn air --spawn-xy 60000,0`, clear of any wall), at 1280x720. Output:
# <out>/<suit>_<shot>/.
# - up_forward (side view): jet, up and forward from 0 ms, sampled at 400 and 800 ms. Correct: the
#   straight legs trail down and back, lined up with the flame. Wrong: knees bent; feet forward
#   while the flame goes back.
# - flat_right (front view): jet and right from 0 ms, sampled at 400 ms. Correct: the body rolls
#   about 10 degrees toward the key, the straight legs out to the suit's left, about 35 degrees from
#   the body (the side limit), about 45 from vertical when hovering, along the flame (the upper
#   thighs may touch). Wrong: legs flung horizontal, splits.
# - flat_forward (side view): jet and forward, no up, sampled at 400 ms. Correct: the legs back
#   about 55 degrees from the body. Wrong: legs flung horizontal.
# - up_back (side view): jet, up and back, sampled at 400 ms. Correct: the straight legs down and
#   forward along the flame.
# - down_forward (side view): jet, down and forward, sampled at 300 ms. Correct: the legs as without
#   a swing (seated with a forward lean, feet down). Wrong: legs swung.
# - pure_up (side view): jet straight up, sampled at 600 ms. Correct: the legs as without a swing.
# - coast_landing (side view): forward with no jet from 10 m, sampled at 400 and 1400 ms. Correct:
#   at 400 ms the legs swung back (a flat steer in open air); at 1400 ms, just before touchdown,
#   the legs back down in the landing pose. Wrong: legs still swung at 1400 ms.
# Wrong in every shot: legs that move only once the jet fires (the swing follows the keys, like the
# thruster pre-aim); a gun inside a leg. Extra arguments after the output directory go to the
# scene viewer. Run `bazel build //tools/scene_viewer` first; this only runs the already-built
# binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/leg_swing_a_directions"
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
        --map ubd_drop \
        --spawn air \
        --spawn-xy 60000,0 \
        --do "$script" \
        --at "$at" \
        "$@"
}
for suit in light medium heavy; do
    shot "$suit" up_forward side "jet:1500@0,thrust_z:u:1500@0,move:f:1500@0" 400,800 "$@"
    shot "$suit" flat_right front "jet:1500@0,move:r:1500@0" 400 "$@"
    shot "$suit" flat_forward side "jet:1500@0,move:f:1500@0" 400 "$@"
    shot "$suit" up_back side "jet:1500@0,thrust_z:u:1500@0,move:b:1500@0" 400 "$@"
    shot "$suit" down_forward side "jet:600@0,thrust_z:d:600@0,move:f:600@0" 300 "$@"
    shot "$suit" pure_up side "jet:1500@0,thrust_z:u:1500@0" 600 "$@"
    shot "$suit" coast_landing side "move:f:1600@0" 400,1400 "$@"
done
