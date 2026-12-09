#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The resting utility arm with the head pitched, mid detail (--suit-model body), 1280x720: every
# suit with the arm-slot gun (the railgun) and once with the grapple launcher on the utility arm,
# switched to the small gun (slot 2) at 0 so no robot-carried gun is drawn, looks to pitch <p> at 0
# (<p> in -89, 0, 60, 89) and is shot at 600, from the side and the back. Loadouts as
# arm_layout_a_hang.sh. Output: <out>/<item>/<suit>/pitch<p>/<camera>/.
# Correct: the base ball sits on the yoke behind the neck, level with or above the shoulders; no
# part of the resting arm rises above the helmet; looking up, the helmet never enters the arm.
# Wrong: the arm standing above the head (an A-frame or antennae), the helmet clipping the arm,
# the base floating off the back.
# Over-corrected: the base sunk so low it reads as a pack mount again.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="generated/sv/high-base-short-arm/arm_base_a_rest_look"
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
        for pitch in -89 0 60 89; do
            for camera in side back; do
                "$V" --out "$out/$item/$suit/pitch$pitch/$camera" --suit "$suit" \
                    --suit-model body --arm-item "$item" --weapons "$(loadout "$suit")" \
                    --camera "$camera" --do "switch:2@0,look:0,$pitch@0" --at 600 \
                    --size 1280x720 "$@"
            done
        done
    done
done
