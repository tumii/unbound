#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Standing: each suit alone, standing, with the default suit model (mesh), shot from the front, the
# side, the back and three-quarter (the suit turned 45 degrees by a look at 0 ms, shot with the
# front camera) at 1280x720 and 1920x1080, 3.5 m away.
# Output: <out>/<suit>_<size>/<view>/.
# Correct: the light a slim dark figure with a breastplate of two chevrons, shoulder caps, plates
# on the outer forearms and the front of the shins, bare undersuit on upper arms, thighs and
# abdomen; the medium and heavy plated all over: the chevron cascade from sternum to abdomen,
# hexagonal plates all around all four limb segments, three neck rings; all three smooth round
# boots with no flat sides and a
# faceted helmet with a cluster of optics in the effect colour and a grille below them, a spine
# ridge with two lobes on the back, recessed nozzles under the pack, on its sides and (medium,
# heavy) at the rear of the shins; undersuit at elbows, knees, hips and waist; the emissive slits
# under the lowest chevron and on the pack lobes. Wrong: a plate floating off the body, the
# undersuit poking through a plate, plates flickering inside each other, optics facing backward,
# a thruster ball anywhere, left and right swapped.
# Extra arguments after the output directory go to the scene viewer. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/deep_plates_a_standing"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
V=bazel-bin/tools/scene_viewer/scene_viewer

for suit in light medium heavy; do
    for size in 1280x720 1920x1080; do
        for camera in front side back; do
            "$V" \
                --out "$out/${suit}_${size}/$camera" \
                --suit "$suit" --ego-team 2 \
                --camera "$camera" \
                --distance 3500 \
                --size "$size" \
                --at 100 \
                "$@"
        done
        "$V" \
            --out "$out/${suit}_${size}/three_quarter" \
            --suit "$suit" --ego-team 2 \
            --camera front \
            --distance 3500 \
            --size "$size" \
            --do "look:45,0@0" \
            --at 400 \
            "$@"
    done
done
