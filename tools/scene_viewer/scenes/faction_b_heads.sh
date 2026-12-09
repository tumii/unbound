#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Every faction's helmet -- each suit alone (ego team 0 MERC, 1 CORE, 2 DEEP), standing, no gun (the
# strapped melee weapon only), with armour, from the front, the side, a quarter view, a rear quarter and the back at
# close range (1.5 m from the head, body-frame free camera at head height), plus per suit one side
# shot holding a two-handed gun at aim and one back shot with a full loadout stowed (`stowed`), at
# 1280x720. Output: <out>/team<team>_<suit>_<view>_1280x720/.
# Correct: MERC shows a flat-faceted white dome, one long narrow glowing slit wrapping round the
# sides, glowing stitch marks across it (light 1, medium 2, heavy 4) and two distinct wedges sweeping
# back and out behind the head; DEEP shows the compound-optics helmet (a row of small glowing optics half sunk in
# the front, a chin guard flowing out of the dome); CORE shows a smooth head tapering into a longer,
# narrower chin with two large glowing orb eyes in the optics colour, each emerging straight from
# the smooth head with no ring, rim or recess, on all three suits. Wrong: a CORE head with small
# optics as well; domes floating off the head or buried in it; a crease, gap or dark line round a
# dome; facets on the crown or chin; a pointed beak of a chin; a gun passing through a dome; a MERC helmet with optic spheres,
# a slit dark or broken at a facet edge, stitches merged into one blob, a blade inside a stowed gun.
# Extra arguments after the output directory go to the scene viewer. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/faction/faction_b_heads"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
V=bazel-bin/tools/scene_viewer/scene_viewer

suits=(
    "light:1670:sword,pistol,chaingun_s,none,none,none:switch:2@0"
    "medium:1845:sword,pistol,chaingun_s,chaingun_m,none,none:switch:3@0"
    "heavy:2020:sword,shotgun,chaingun_s,disc_launcher_m,mortar,none:switch:3@0"
)

for team in 0 1 2; do
    for row in "${suits[@]}"; do
        IFS=: read -r suit height weapons switch_verb switch_at <<<"$row"
        for view in "front:0,1500" "side:1500,10" "quarter:1060,1060" "rearquarter:1060,-1060" "back:0,-1500"; do
            name="${view%%:*}"
            "$V" --out "$out/team${team}_${suit}_${name}_1280x720" --ego-team "$team" \
                --suit "$suit" --suit-model mesh --weapons sword,none,none,none,none,none \
                --camera free --camera-frame body --camera-at "${view#*:},$height" \
                --look-at "0,10,$height" --at 100 --size 1280x720 "$@"
        done
        "$V" --out "$out/team${team}_${suit}_gun_1280x720" --ego-team "$team" \
            --suit "$suit" --suit-model mesh --weapons "$weapons" \
            --camera free --camera-frame body --camera-at "1500,10,$height" \
            --look-at "0,10,$height" --do "$switch_verb:$switch_at" --at 300 --size 1280x720 "$@"
        "$V" --out "$out/team${team}_${suit}_stowed_1280x720" --ego-team "$team" \
            --suit "$suit" --suit-model mesh --weapons "$weapons" \
            --camera free --camera-frame body --camera-at "0,-1500,$height" \
            --look-at "0,10,$height" --at 300 --size 1280x720 "$@"
    done
done
