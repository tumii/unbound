#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The melee grip on the left forearm armour, its grab, the swing's arc and the put-back, 1280x720,
# every suit, mesh and body mode, from the side and the front. The melee slot is drawn at 0; the
# swing scripted at 300 commits at 300: the 250 ms swing's first 25 ms are the grab (300 to 325),
# the 225 ms arc follows (to 550), and the 50 ms put-back runs in the cooldown (550 to 600).
# Output: <out>/<model>/<suit>/<camera>/.
# Correct: at 300 a short flat grip (10 cm) lies along the outer side of the left forearm armour
# on a thin rail, its front at the armour's front edge. In the grab the left hand bends sideways
# to the pinky side and opens, the grip slides straight forward off the rail into the palm and the
# hand closes. The arc then runs with the blade out almost at once (one frame). At its end the
# blade is gone: the closed hand comes back beside the forearm, opens, the grip slides back onto
# the rail and the hand turns back.
# Wrong: no grab (the blade appears at the arc start), the grip moving sideways rather than
# forward, the blade growing over many frames, the grip popping back with no slide, a 20 cm stub
# or a blade at rest. Accepted: the hand jumps from the grab pose to the arc start; a small elbow
# step on the way back; clipping anywhere.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="generated/sv/fold-b-melee"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
V=bazel-bin/tools/scene_viewer/scene_viewer

at="300,305,310,315,320,325,330,335,340,360,450,550,555,560,570,580,590,595,600,620"

for model in body mesh; do
    for suit in light medium heavy; do
        for camera in side front; do
            "$V" --out "$out/$model/$suit/$camera" --suit "$suit" --suit-model "$model" \
                --weapons sword,pistol --camera "$camera" --do "switch:0@0,fire@300" --at "$at" \
                --size 1280x720 "$@"
        done
    done
done
