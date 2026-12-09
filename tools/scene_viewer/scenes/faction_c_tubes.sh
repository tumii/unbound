#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The auxiliary tubes of all three factions through a switch, mesh model, 1280x720, 2.5 m from the
# camera. Per faction (team 0 MERC, 1 CORE, 2 DEEP) a medium and a heavy settle on the melee slot,
# draw their small gun (slot 1) at 300 and switch to their medium gun (slot 2) at 800, from the back
# and the side.
# Output: <out>/<faction>/<suit>/<camera>/.
# Correct: DEEP's ring spacing follows each tube's path length, so a folded tube's rings sit closer
# and spread as the tube stretches carrying a gun to the hand-over; the utility arm's length is
# fixed by its joints, so it does not compress. Rings at sleeve joints only, in the player's hue,
# unbroken bands, sleeves continuous along the curve; CORE's and MERC's tubes as in
# tubes_a_switch.sh. Wrong: sleeves detached from each other, rings floating off the tube or white,
# a telescope through the pack. Extra arguments after the output directory go to the scene viewer.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary. Re-shoot of
# the rings at range and in a warm player colour: add `--distance 5000 --body-color F0783C`.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/faction_c_tubes"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
V=bazel-bin/tools/scene_viewer/scene_viewer

loadout() {
    case "$1" in
        medium) echo "sword,chaingun_s,disc_launcher_m,pistol,none,railgun" ;;
        heavy) echo "sword,chaingun_s,disc_launcher_m,pistol,mortar,railgun" ;;
    esac
}

for faction in merc:0 core:1 deep:2; do
    name="${faction%%:*}"
    team="${faction##*:}"
    for suit in medium heavy; do
        for camera in back side; do
            "$V" --out "$out/$name/$suit/$camera" --ego-team "$team" --suit "$suit" \
                --suit-model mesh --distance 2500 --weapons "$(loadout "$suit")" \
                --camera "$camera" --do "switch:0@0,switch:1@300,switch:2@800" \
                --at 250,330,450,820,900,950 --size 1280x720 "$@"
        done
    done
done
