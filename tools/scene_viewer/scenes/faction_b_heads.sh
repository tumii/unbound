#!/usr/bin/env bash
# Every faction's helmet -- each suit alone (ego team 0 MERC, 1 CORE, 2 DEEP), standing, no gun (the
# strapped melee weapon only), with armour, from the front, the side and a quarter view at close
# range (1.5 m from the head, body-frame free camera at head height), plus one side shot per suit
# holding a two-handed gun at aim, at 1280x720. Output: <out>/team<team>_<suit>_<view>_1280x720/.
# Correct: MERC and DEEP show the compound-optics helmet (a row of small glowing optics half sunk in
# the front, a chin guard flowing out of the dome); CORE shows a smooth head tapering into a longer,
# narrower chin with two large glowing orb eyes in the optics colour, each ringed all round by one
# even thin dark line, on all three suits. Wrong: a CORE head with small optics as well; domes
# floating off the head or buried in it; a jagged crease round a dome; a dark line only along part
# of a dome; a pointed beak of a chin; a gun passing through a dome. Extra arguments after the
# output directory go to the scene viewer. Run `bazel build //tools/scene_viewer` first; this only
# runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/faction/faction_b_heads}"
shift || true
V=bazel-bin/tools/scene_viewer/scene_viewer

suits=(
    "light:1670:melee,pistol,chaingun_s,none,none,none:switch:2@0"
    "medium:1845:melee,pistol,chaingun_s,chaingun_m,none,none:switch:3@0"
    "heavy:2020:melee,pistol,chaingun_s,chaingun_m,none,none:switch:3@0"
)

for team in 0 1 2; do
    for row in "${suits[@]}"; do
        IFS=: read -r suit height weapons switch_verb switch_at <<<"$row"
        for view in "front:0,1500" "side:1500,10" "quarter:1060,1060"; do
            name="${view%%:*}"
            "$V" --out "$out/team${team}_${suit}_${name}_1280x720" --ego-team "$team" \
                --suit "$suit" --suit-model mesh --weapons melee,none,none,none,none,none \
                --camera free --camera-frame body --camera-at "${view#*:},$height" \
                --look-at "0,10,$height" --at 100 --size 1280x720 "$@"
        done
        "$V" --out "$out/team${team}_${suit}_gun_1280x720" --ego-team "$team" \
            --suit "$suit" --suit-model mesh --weapons "$weapons" \
            --camera free --camera-frame body --camera-at "1500,10,$height" \
            --look-at "0,10,$height" --do "$switch_verb:$switch_at" --at 300 --size 1280x720 "$@"
    done
done
