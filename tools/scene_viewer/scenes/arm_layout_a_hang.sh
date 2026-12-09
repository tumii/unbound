#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Every suit at rest, mid detail (--suit-model body), from behind, the side and the front, 2.5 m
# away, switched to the small gun (slot 2) at 0 so no robot-carried gun is drawn, shot at 1400,
# 1280x720; once with the arm-slot gun (the railgun) and once with the grapple launcher on the
# utility arm. Loadouts: light sword,pistol,chaingun_s,none,none,railgun; medium
# sword,pistol,chaingun_s,disc_launcher_m,none, railgun; heavy
# sword,shotgun,chaingun_s,disc_launcher_m,mortar,railgun.
# Output: <out>/<item>/<suit>/<camera>/.
# Correct: the arm gun (and on the heavy the mortar on the left twin arm) stands muzzle up behind
# the pack, clear of the stows, the head, the orbs and the other hanging gun; the arms rest clear of
# everything; the railgun is short.
# Wrong: a gun or arm inside the pack, a stow, an orb or the helmet; a gun floating off the claws.
# Over-corrected: the gun hangs so far back or high that it reads as detached.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="generated/sv/utility-arm-layout/arm_layout_a_hang"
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
            "$V" --out "$out/$item/$suit/$camera" --suit "$suit" --suit-model body \
                --arm-item "$item" --weapons "$(loadout "$suit")" --camera "$camera" \
                --distance 2500 --do "switch:2@0" --at 1400 --size 1280x720 "$@"
        done
    done
done
