#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# CORE's grown skin on the female body -- each suit alone on team 1, `--gender female`, standing,
# whole body at 2.5 m (body-frame free camera at half the suit's height): front, side, a quarter
# view and the back with only the strapped melee weapon, plus one back and one side shot with a
# full loadout stowed, at 1280x720. Output: <out>/<suit>_<view>_1280x720/.
# Correct: on every suit, two breasts in the slate-blue rough skin with a valley between them and
# no pectoral bulge above them; a narrow waist; the round seat and a slight hip flare under the
# pack; the lats, trapezius, deltoids, arm, thigh and calf forms as on the male; left and right
# mirror images. On the heavy, a milky dome over each breast, two separate domes with the valley's
# skin showing between them, and the shoulder, shin and boot domes as on the male.
# Wrong: a pectoral ridge over the breasts; a crease, seam, hole or shading spike where a breast or
# the seat meets the skin; a dome floating off a breast, cutting into it, or one dome bridging
# both; a muscle through the pack, a stowed gun or a thruster orb. Extra arguments after the output
# directory go to the scene viewer. Run `bazel build //tools/scene_viewer` first; this only runs
# the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/female/female_d_core_skin"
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
        "$V" --out "$out/${suit}_${name}_1280x720" --ego-team 1 --gender female \
            --suit "$suit" --suit-model mesh --weapons sword,none,none,none,none,none \
            --camera free --camera-frame body --camera-at "${view#*:},$height" \
            --look-at "0,10,$height" --at 100 --size 1280x720 "$@"
    done
    for view in "stowed_back:0,-2500" "stowed_side:2500,10"; do
        name="${view%%:*}"
        "$V" --out "$out/${suit}_${name}_1280x720" --ego-team 1 --gender female \
            --suit "$suit" --suit-model mesh --weapons "$weapons" \
            --camera free --camera-frame body --camera-at "${view#*:},$height" \
            --look-at "0,10,$height" --at 300 --size 1280x720 "$@"
    done
done
