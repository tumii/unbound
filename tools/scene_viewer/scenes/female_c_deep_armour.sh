#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# DEEP's scale plates on the female body -- each suit alone on team 2, `--gender female`,
# standing, whole body at 2.5 m (body-frame free camera at half the suit's height): front, side, a
# quarter view and the back with only the strapped melee weapon, a front view from knee height
# looking up at the chest, plus one side shot with a full loadout stowed, at 1280x720. Output:
# <out>/<suit>_<view>_1280x720/.
# Correct: on every suit, the breastplate curves over both breasts with a visible valley between
# them and reaches below them and round their flanks; left and right are mirror images. On the
# medium and the heavy the chevrons bend over the breasts, their lit lips unbroken. No undersuit
# shows through, under or beside the plates. On the heavy, the curved chest shell is one dome over
# both breasts, with the chevrons showing at its edges. On medium and heavy, the hip tassets hang
# from the widest point of the hips and flare out like a short skirt, and the pelvis cascade sits
# over the round seat.
# Wrong: a breast poking through a plate; a flat plate cutting across the breasts; a chevron
# through the heavy's chest shell; a tasset floating off the hip at its top edge; a plate through a
# stowed gun or an orb. Extra arguments after the output directory go to the scene viewer. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/ai/unbound/generated/sv/female-deep-armour/female_c_deep_armour"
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
    for view in "front:0,2500,$height" "side:2500,10,$height" "quarter:1770,1770,$height" \
        "back:0,-2500,$height" "low_front:0,2200,500"; do
        name="${view%%:*}"
        "$V" --out "$out/${suit}_${name}_1280x720" --ego-team 2 --gender female \
            --suit "$suit" --suit-model mesh --weapons sword,none,none,none,none,none \
            --camera free --camera-frame body --camera-at "${view#*:}" \
            --look-at "0,10,$height" --at 100 --size 1280x720 "$@"
    done
    "$V" --out "$out/${suit}_stowed_side_1280x720" --ego-team 2 --gender female \
        --suit "$suit" --suit-model mesh --weapons "$weapons" \
        --camera free --camera-frame body --camera-at "2500,10,$height" \
        --look-at "0,10,$height" --at 300 --size 1280x720 "$@"
done
