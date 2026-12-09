#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Standing: each suit holds its largest hand-held gun (the light's small grenade launcher, switch:2;
# the medium's and heavy's medium chaingun, switch:3), seen from the side at 1280x720 and 1920x1080,
# looking at -89, -45, 0, +45 and +89 degrees (one frame each, 400 ms apart after the 150 ms switch,
# so the motion has settled). Output: <out>/<suit>_<weapon>_<size>/. Correct: the head follows the
# look further than the torso; looking up the torso bends forward a little toward the gun; looking
# down it bends forward toward the look, bending at the waist with the chest closed on the abdomen;
# the right hand is on the grip in every frame; the gun is outside the body; the pack and stowed
# guns sit on the back. Wrong: the gun inside the chest or head; a gap or notch between chest and
# abdomen; the right hand off the grip; the visor pointing away from the look. Extra arguments after
# the output directory go to the scene viewer, so `body_motion_a_standing_pitch.sh <out>
# --body-motion off` shows the rigid body. Run `bazel build //tools/scene_viewer` first; this only
# runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/body_motion_a_standing_pitch"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
looks="look:0,-89@200,look:0,-45@600,look:0,0@1000,look:0,45@1400,look:0,89@1800"
at="550,950,1350,1750,2150"
for suit in light medium heavy; do
    if [[ "$suit" == light ]]; then
        weapons="sword,pistol,grenade_launcher_s,none,none,none"
        largest=grenade_launcher_s
        largest_slot=2
    else
        weapons="sword,pistol,chaingun_s,chaingun_m,none,none"
        largest=chaingun_m
        largest_slot=3
    fi
    for size in 1280x720 1920x1080; do
        bazel-bin/tools/scene_viewer/scene_viewer \
            --out "$out/${suit}_${largest}_${size}" \
            --suit "$suit" \
            --weapons "$weapons" \
            --camera side \
            --distance 3500 \
            --size "$size" \
            --do "switch:${largest_slot}@0,${looks}" \
            --at "$at" \
            "$@"
    done
done
