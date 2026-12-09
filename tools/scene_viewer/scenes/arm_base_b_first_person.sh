#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The view while aiming the arm gun, first person, mid detail (--suit-model body), 1280x720: every
# suit draws the arm-slot railgun (slot 5 at 0), looks to pitch <p> at 600 (<p> in -89, -60, 0, 60,
# 89) and is shot at 1400; the heavy also draws the mortar on its left twin arm (slot 4 at 0).
# Loadouts as arm_layout_a_hang.sh. Output: <out>/<suit>_slot<n>/pitch<p>/.
# Correct: the crosshair is never covered by the arm or its gun, straight down included.
# Wrong: an arm segment or the gun across the screen centre.
# Not judged here: the third-person look of the drawn arm (arm_layout_b_fire.sh).
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="generated/sv/high-base-short-arm/arm_base_b_first_person"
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
        for pitch in -89 -60 0 60 89; do
            "$V" --out "$out/${suit}_slot$slot/pitch$pitch" --suit "$suit" --suit-model body \
                --arm-item weapon --weapons "$(loadout "$suit")" --camera first \
                --do "switch:$slot@0,look:0,$pitch@600" --at 1400 --size 1280x720 "$@"
        done
    done
done
