#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# As arm_layout_a_hang.sh in high detail (--suit-model mesh): every suit at rest, from behind, the
# side and the front, 2.5 m away, switched to the small gun (slot 2) at 0, shot at 1400, 1280x720;
# once with the arm-slot gun (the railgun) and once with the grapple launcher on the utility arm;
# the heavy also shows its left twin arm.
# Output: <out>/<item>/<suit>/<camera>/.
# Correct: the main arm reads as suit armour: team-coloured round sleeves over a dark core, a thin
# player-colour ring glowing at each sleeve end, dark ball joints, armour-coloured chamfered claws
# on the gun's rail; the heavy's twin arm looks the same.
# Wrong: arm parts in the player colour; gaps between sleeve and joint; claws off the rail; a
# plain cylinder or box among the meshes (a fallback).
# Over-corrected: sleeves visibly thicker than the mid-detail arm; rings brighter than the chevron
# lips. Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/arm_mesh/arm_mesh_a_hang"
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

for item in weapon grapple; do
    for suit in light medium heavy; do
        for camera in back side front; do
            "$V" --out "$out/$item/$suit/$camera" --suit "$suit" --suit-model mesh \
                --arm-item "$item" --weapons "$(loadout "$suit")" --camera "$camera" \
                --distance 2500 --do "switch:2@0" --at 1400 --size 1280x720 "$@"
        done
    done
done
