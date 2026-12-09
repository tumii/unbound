#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The settled arm-gun firing poses across the pitch range, mid detail (--suit-model body), 1280x720:
# every suit draws the arm-slot railgun (switch to slot 5 at 0), looks to pitch <p> at 600 and is
# shot at 1400, for <p> in -89, -60, -30, 0, 30, 60, 89, from the side and the front; the heavy also draws
# the mortar on its left twin arm (slot 4).
# Loadouts as arm_layout_a_hang.sh. Output: <out>/<suit>_slot<n>/pitch<p>/<camera>/.
# Correct: from -60 to +60 the arm holds the gun's rail and nothing passes through the head, body,
# pack, orbs or stows, and the elbow never flips between pitches; at -89 and +89 contact with the
# yoke, neck or chest and a short slip of the claws are accepted, but no gun or arm segment enters
# the helmet.
# Wrong: claws off the rail, the gun through the chest or helmet, an elbow jump.
# Not judged here: the motion while drawing.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="generated/sv/utility-arm-layout/arm_layout_b_fire"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
V=bazel-bin/tools/scene_viewer/scene_viewer

loadout() {
    case "$1" in
        light) echo "sword,pistol,chaingun_s,none,none,railgun" ;;
        medium) echo "sword,pistol,chaingun_s,disc_launcher_m,none,railgun" ;;
        heavy) echo "sword,shotgun,chaingun_s,disc_launcher_m,mortar,railgun" ;;
    esac
}

for suit in light medium heavy; do
    slots="5"
    if [ "$suit" = heavy ]; then slots="5 4"; fi
    for slot in $slots; do
        for pitch in -89 -60 -30 0 30 60 89; do
            for camera in side front; do
                "$V" --out "$out/${suit}_slot$slot/pitch$pitch/$camera" --suit "$suit" \
                    --suit-model body --arm-item weapon --weapons "$(loadout "$suit")" \
                    --camera "$camera" --do "switch:$slot@0,look:0,$pitch@600" --at 1400 \
                    --size 1280x720 "$@"
            done
        done
    done
done
