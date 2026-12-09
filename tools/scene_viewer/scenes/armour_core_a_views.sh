#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# CORE's grown muscle -- each suit alone on team 1, standing, whole body at 2.5 m (body-frame free
# camera at half the suit's height): front, side, a quarter view and the back with only the strapped
# melee weapon, plus one back and one side shot with a full loadout stowed, at 1280x720.
# Output: <out>/<suit>_<view>_1280x720/.
# Correct: smooth pectorals, abdominals, trapezius, deltoids, arm, thigh, glute and calf forms in the
# slate-blue rough skin, flowing into the body with no plate; the light lean, the medium fuller, the
# heavy bulky. Wrong: lumps or tumours; a crease, seam, hole or shading spike where a muscle meets
# the skin; a plate or shell on any part; a muscle through the pack, a stowed gun or a thruster orb;
# a thruster mount or arm socket floating off the skin. Extra arguments after the output directory
# go to the scene viewer. Run `bazel build //tools/scene_viewer` first; this only runs the
# already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/armour_core_a_views"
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
        "$V" --out "$out/${suit}_${name}_1280x720" --ego-team 1 \
            --suit "$suit" --suit-model mesh --weapons sword,none,none,none,none,none \
            --camera free --camera-frame body --camera-at "${view#*:},$height" \
            --look-at "0,10,$height" --at 100 --size 1280x720 "$@"
    done
    for view in "stowed_back:0,-2500" "stowed_side:2500,10"; do
        name="${view%%:*}"
        "$V" --out "$out/${suit}_${name}_1280x720" --ego-team 1 \
            --suit "$suit" --suit-model mesh --weapons "$weapons" \
            --camera free --camera-frame body --camera-at "${view#*:},$height" \
            --look-at "0,10,$height" --at 300 --size 1280x720 "$@"
    done
done
