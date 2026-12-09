#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The glutes behind the hips and what lies on them, all three factions (team 0 MERC, 1 CORE,
# 2 DEEP) and all three suits, suit model mesh, standing, 1280x720, at 400 ms. Free camera in the
# body frame, every camera 1.5 m from the pelvis, outside the radius within which the viewer hides
# the body; field of view 45 degrees, so the frame runs from the knees to the chest.
# Views, each shaded and clay, no gun (the strapped melee weapon only): `back` from straight
# behind at hip height; `side` from the wearer's right; `quarter` from behind, beside and a little
# above, where the cheek's outline against the thigh and the trunks on it show; `low` from behind
# and below the hips, looking up at the fold under the cheeks. Then `back_gun` and `quarter_gun`,
# shaded, with a small-slot gun stowed on the back.
# Output: <out>/<faction>/<suit>/<view>_<shaded|clay>/.
# Correct: the lower back curves out into two rounded cheeks that run into the thighs; the
# main-thruster trunks lie on the cheeks and the stowed gun above them; DEEP's hip tassets lie on
# the cheek's side, MERC's and DEEP's front plates are unchanged. Wrong: a box edge at the pelvis'
# back; a trunk or a plate sunk into a cheek or floating off it; a cheek touching an orb or the
# stowed gun; a seam or a step where the cheek meets the pelvis or the thigh. Over-corrected: the
# cheeks read as a shelf or as two balls stuck on.
# Extra arguments after the output directory go to the scene viewer. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/seat_form_a_views"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
V=bazel-bin/tools/scene_viewer/scene_viewer

hip_height_of() {
    case "$1" in
        light) echo 1000 ;;
        medium) echo 1110 ;;
        heavy) echo 1210 ;;
    esac
}

views() {
    local h="$1"
    echo "back 0,-1500,$h"
    echo "side 1500,-40,$h"
    echo "quarter 950,-1100,$((h + 350))"
    echo "low 500,-1300,$((h - 550))"
}

for faction in merc:0 core:1 deep:2; do
    name="${faction%%:*}"
    team="${faction##*:}"
    for suit in light medium heavy; do
        h="$(hip_height_of "$suit")"
        common=(
            --ego-team "$team"
            --suit "$suit"
            --suit-model mesh
            --camera free
            --camera-frame body
            --look-at "0,-40,$h"
            --fov 45
            --size 1280x720
            --at 400
        )
        while read -r view camera_at; do
            for mesh_view in shaded clay; do
                "$V" --out "$out/$name/$suit/${view}_${mesh_view}" "${common[@]}" \
                    --weapons sword,none,none,none,none,none --mesh-view "$mesh_view" \
                    --camera-at "$camera_at" "$@"
            done
        done < <(views "$h")
        while read -r view camera_at; do
            case "$view" in
                back | quarter)
                    "$V" --out "$out/$name/$suit/${view}_gun_shaded" "${common[@]}" \
                        --weapons sword,pistol,chaingun_s,none,none,none --do "switch:0@0" \
                        --camera-at "$camera_at" "$@"
                    ;;
            esac
        done < <(views "$h")
    done
done
