#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# MERC's faceted plates on the female body -- each suit alone on team 0, `--gender female`,
# standing, whole body at 2.5 m (body-frame free camera at half the suit's height): front, side, a
# quarter view and the back with only the strapped melee weapon, plus one side shot with a full
# loadout stowed, at 1280x720. Output: <out>/<suit>_<view>_1280x720/.
# Correct: on every suit, the chest plate shows two angular breast forms with a valley between
# them, made of flat facets in MERC's plate colour. No undersuit shows between the forms or under
# the plate's edges. From the side, two rounded-angular forms, not one pointed prow. The heavy's
# chest shell sits over the middle of the gem. The waist, the slimmer arms and legs and the pelvis
# plate over the round seat match female_a_bodies.sh's forms.
# Wrong: undersuit poking through the chest plate; a single central ridge with no valley; a plate
# floating more than a hand's width off the body; a plate through a stowed gun or an orb. Extra
# arguments after the output directory go to the scene viewer. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/female/female_b_merc_armour"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
V=bazel-bin/tools/scene_viewer/scene_viewer

suits=(
    "light:900:sword,pistol,chaingun_s,none,none,none"
    "medium:1000:sword,pistol,chaingun_s,chaingun_m,none,none"
    "heavy:1100:sword,shotgun,chaingun_s,disc_launcher_m,mortar,none"
)

for row in "${suits[@]}"; do
    IFS=: read -r suit height weapons <<<"$row"
    for view in "front:0,2500" "side:2500,10" "quarter:1770,1770" "back:0,-2500"; do
        name="${view%%:*}"
        "$V" --out "$out/${suit}_${name}_1280x720" --ego-team 0 --gender female \
            --suit "$suit" --suit-model mesh --weapons sword,none,none,none,none,none \
            --camera free --camera-frame body --camera-at "${view#*:},$height" \
            --look-at "0,10,$height" --at 100 --size 1280x720 "$@"
    done
    "$V" --out "$out/${suit}_stowed_side_1280x720" --ego-team 0 --gender female \
        --suit "$suit" --suit-model mesh --weapons "$weapons" \
        --camera free --camera-frame body --camera-at "2500,10,$height" \
        --look-at "0,10,$height" --at 300 --size 1280x720 "$@"
done
