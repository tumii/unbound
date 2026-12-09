#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The throw ending on the release point, every suit, aim level, 45 degrees up and 45 degrees down,
# seen from the side and from the front in third person (orbit cameras 3500mm out, outside every
# suit's camera hide volume). A grenade tap at 100ms commits the windup, which ends at about 590ms;
# the swing runs 590-650ms, the grenade leaves at about 650ms from the hand, the hand rests on that
# point until about 710ms, swings back to the fling-ready pose over the right shoulder by about
# 780ms and is idle by about 850ms (each +-10ms for the tick the shot falls on).
# Correct: at 650-710ms the hand stands still right of and above the eye (on the medium just right
# of it, at eye height), the grenade leaves from the hand; on the heavy the hand is beside the head,
# not far out to the side. Known: on the medium the arm grazes the helmet by about 2mm. Wrong: the
# arm through the helmet; the grenade away from the hand; the hand moving during 650-710ms. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="generated/sv/throw-in-view/side"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
shots=560,590,610,630,650,660,680,700,710,720,740,760,780,800,850
for suit in light medium heavy; do
    for pitch in 0 45 -45; do
        for camera in side front; do
            bazel-bin/tools/scene_viewer/scene_viewer \
                --out "$out/${suit}_pitch${pitch}_${camera}" \
                --suit "$suit" \
                --camera "$camera" \
                --distance 3500 \
                --size 1280x720 \
                --do "look:0,${pitch}@0,throw@100" \
                --at "$shots" "$@"
        done
    done
done
