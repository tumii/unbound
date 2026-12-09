#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The throw ending on a release point the thrower sees, every suit, aim level, 45 degrees up and 45
# degrees down. Two views per case: the game's first-person camera (`first`), and a free camera
# behind the head (`behind`: 1000mm behind and 250mm above the eye, looking at a point 1500mm ahead
# at eye height), which lies outside every suit's camera hide volume (capsule radius 300/500/700mm
# plus 150mm), so the body is drawn and the hand can be judged against the helmet. A grenade tap
# at 100ms commits the windup, which ends at about 590ms; the swing runs 590-650ms, the grenade
# leaves at about 650ms, the hand rests on the release point until about 710ms, is back at the
# fling-ready pose by about 780ms and idle by about 850ms (each +-10ms).
# Correct (first): at 650-710ms the hand and the round are at the right edge of the view, upper
# right on the light and heavy, right of centre at the crosshair's height on the medium, the same
# place at every pitch; the crosshair stays clear. Wrong: nothing of the arm in view at 650-710ms;
# the hand covering the crosshair. Run `bazel build //tools/scene_viewer` first; this only runs the
# already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="generated/sv/throw-in-view/first"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
shots=560,590,610,630,650,660,680,700,710,720,740,760,780,800,850
for row in light:1665 medium:1840 heavy:2015; do
    suit="${row%%:*}"
    eye="${row#*:}"
    for pitch in 0 45 -45; do
        bazel-bin/tools/scene_viewer/scene_viewer \
            --out "$out/${suit}_pitch${pitch}_first" \
            --suit "$suit" --camera first --size 1280x720 \
            --do "look:0,${pitch}@0,throw@100" --at "$shots" "$@"
        bazel-bin/tools/scene_viewer/scene_viewer \
            --out "$out/${suit}_pitch${pitch}_behind" \
            --suit "$suit" --camera free --camera-frame body \
            --camera-at "0,-1000,$((eye + 250))" --look-at "0,1500,$eye" --size 1280x720 \
            --do "look:0,${pitch}@0,throw@100" --at "$shots" "$@"
    done
done
