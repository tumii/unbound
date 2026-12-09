#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The utility arm's root and the carrier tubes' bases, all three factions (team 0 MERC, 1 CORE,
# 2 DEEP), suit model mesh, standing, 1280x720, at 400 ms. Free camera in the body frame, every
# camera at least 0.85 m from the body's axis (0.95 m on the heavy), outside the radius within
# which the viewer hides the body.
# Root views, no gun (the strapped melee weapon only), per faction and suit: `above` looks down
# from behind and beside onto the pad's top ring, past the arm's first segment (field of view 30
# degrees on the light and medium); `low` looks from behind, beside and slightly below the root at
# the pad's underside; on the heavy also `both` (the utility arm's root and the large arm's from
# behind and above), `low_left` (the large arm's root) and `level` (the utility arm's root from
# behind and beside at the pad's own height, field of view 20 degrees). Tube view, CORE and DEEP
# medium with a small and a medium gun stowed: `tube_base` looks from the wearer's right, between
# the back and the stowed guns, at the first pieces of the right tubes where they leave the back
# (field of view 30 degrees).
# Output: <out>/<faction>/<suit>/<view>/.
# Correct: on CORE and DEEP the arm's root ball stands on a low flat round pad a little wider than
# the ball, no cup rim around it, the pad narrowing below its top edge to where the cup's bottom
# was; CORE's pad soft-edged, DEEP's with crisp breaks between top, bevel and underside; MERC
# keeps its cup. CORE's tubes leave the back as flattened round tubes, wider than deep, turning
# round within their first four pieces; DEEP's telescopes are unchanged. Wrong: a gap between ball
# and pad, a flat underside facing a low camera, a pad that reads as a shelf behind the ridge or as
# a second cup, a thruster trunk through the pad, box edges or flat faces on a CORE tube, a step
# between a tube's pieces.
# Extra arguments after the output directory go to the scene viewer. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/arm_pad_a_roots"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
V=bazel-bin/tools/scene_viewer/scene_viewer

root_views() {
    case "$1" in
        light)
            echo "above 450,-760,1850 0,-140,1440 30"
            echo "low 620,-600,1400 0,-140,1440 0"
            ;;
        medium)
            echo "above 450,-780,2000 0,-175,1590 30"
            echo "low 620,-620,1550 0,-175,1590 0"
            ;;
        heavy)
            echo "above 230,-930,2300 230,-150,1825 0"
            echo "low 900,-450,1790 230,-150,1825 0"
            echo "both 0,-960,2350 0,-150,1830 0"
            echo "low_left -900,-450,1790 -230,-150,1825 0"
            echo "level 900,-600,1815 230,-150,1810 20"
            ;;
    esac
}

for faction in merc:0 core:1 deep:2; do
    name="${faction%%:*}"
    team="${faction##*:}"
    for suit in light medium heavy; do
        while read -r view camera_at look_at fov; do
            fov_args=()
            if [ "$fov" != 0 ]; then
                fov_args=(--fov "$fov")
            fi
            "$V" --out "$out/$name/$suit/$view" --ego-team "$team" --suit "$suit" \
                --suit-model mesh --weapons sword,none,none,none,none,none --camera free \
                --camera-frame body --camera-at "$camera_at" --look-at "$look_at" \
                "${fov_args[@]}" --size 1280x720 --at 400 "$@"
        done < <(root_views "$suit")
    done
done

for faction in core:1 deep:2; do
    name="${faction%%:*}"
    team="${faction##*:}"
    "$V" --out "$out/$name/medium/tube_base" --ego-team "$team" --suit medium --suit-model mesh \
        --weapons sword,chaingun_s,disc_launcher_m,pistol,none,railgun --camera free \
        --camera-frame body --camera-at 870,-260,1330 --look-at 130,-130,1250 --fov 30 \
        --size 1280x720 --do "switch:0@0" --at 400 "$@"
done
