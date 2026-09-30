#!/usr/bin/env bash
# PLAN-steep-aim-standoff, criterion 9: each suit holds its side arm (the pistol, switch:1) and
# then its largest hand-held gun (the light's small grenade launcher, switch:2; the medium's and
# heavy's medium chaingun, switch:3), seen from the side at 1280x720 and 1920x1080, looking at
# -89, -60, -30, 0, +30, +60 and +89 degrees (one frame each, 300 ms apart after the 150 ms switch). Output:
# <out>/<suit>_<weapon>_<size>/. Correct: the gun is outside the chest, hip, legs and head in
# every frame, swinging out in front as the look steepens (about half-way out at +-45 degrees);
# the 0 degree frame matches the level pose from before the change. Accepted until
# PLAN-body-motion criterion 12 (developer decision D9): at the steepest looks the right hand may
# be stretched toward the grip and off it. Wrong: the gun inside the body; a gun far from the body
# at +-30 degrees. Run `bazel build //tools/scene_viewer` first; this only runs the already-built
# binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/steep_aim_a_hand_held_side}"
looks="look:0,-89@200,look:0,-60@500,look:0,-30@800,look:0,0@1100,look:0,30@1400,look:0,60@1700,look:0,89@2000"
at="450,750,1050,1350,1650,1950,2250"
for suit in light medium heavy; do
    if [[ "$suit" == light ]]; then
        weapons="melee,pistol,grenade_launcher_s,none,none,none"
        largest=grenade_launcher_s
        largest_slot=2
    else
        weapons="melee,pistol,chaingun_s,chaingun_m,none,none"
        largest=chaingun_m
        largest_slot=3
    fi
    for size in 1280x720 1920x1080; do
        for slot in 1 "$largest_slot"; do
            name=pistol
            [[ "$slot" == "$largest_slot" ]] && name="$largest"
            bazel-bin/tools/scene_viewer/scene_viewer \
                --out "$out/${suit}_${name}_${size}" \
                --suit "$suit" \
                --weapons "$weapons" \
                --camera side \
                --distance 3500 \
                --size "$size" \
                --do "switch:${slot}@0,${looks}" \
                --at "$at"
        done
    done
done
