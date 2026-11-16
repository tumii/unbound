#!/usr/bin/env bash
# The utility arm's root and the carrier tubes' bases, all three factions (team 0 MERC, 1 CORE,
# 2 DEEP), suit model mesh, standing, 1280x720, at 400 ms. Free camera in the body frame, every
# camera at least 0.85 m from the body's axis (0.95 m on the heavy), outside the radius within
# which the viewer hides the body.
# Root views, no gun (the strapped melee weapon only), per faction and suit: `above` looks down
# from behind onto the root; `low` looks from behind, beside and slightly below the root at the
# pad's side and underside; on the heavy also `both` (the utility arm's root and the large arm's
# from behind and above) and `low_left` (the large arm's root). Tube views, CORE and DEEP medium
# with a small and a medium gun stowed: `tube_upper` and `tube_lower` look from behind at the
# first pieces of the right upper and lower tube where they leave the back, `tube_above` looks
# down the back onto both.
# Output: <out>/<faction>/<suit>/<view>/.
# Correct: on CORE and DEEP the arm's root ball stands on a low flat round pad a little wider than
# the ball, no cup rim around it; MERC keeps its cup. CORE's tubes leave the back as flattened
# round tubes, wider than deep, turning round within their first four pieces; DEEP's telescopes are
# unchanged. Wrong: a gap between ball and pad, a pad hanging in the air off the heavy's shoulder,
# a pad that reads as a shelf behind the ridge or as a second cup, box edges or flat faces on a
# CORE tube, a step between a tube's pieces.
# Extra arguments after the output directory go to the scene viewer. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/arm_pad_a_roots}"
shift || true
V=bazel-bin/tools/scene_viewer/scene_viewer

root_views() {
    case "$1" in
        light)
            echo "above 0,-860,1900 0,-140,1440"
            echo "low 620,-600,1400 0,-140,1440"
            ;;
        medium)
            echo "above 0,-870,2050 0,-175,1590"
            echo "low 620,-620,1550 0,-175,1590"
            ;;
        heavy)
            echo "above 230,-930,2300 230,-150,1825"
            echo "low 900,-450,1790 230,-150,1825"
            echo "both 0,-960,2350 0,-150,1830"
            echo "low_left -900,-450,1790 -230,-150,1825"
            ;;
    esac
}

for faction in merc:0 core:1 deep:2; do
    name="${faction%%:*}"
    team="${faction##*:}"
    for suit in light medium heavy; do
        while read -r view camera_at look_at; do
            "$V" --out "$out/$name/$suit/$view" --ego-team "$team" --suit "$suit" \
                --suit-model mesh --weapons sword,none,none,none,none,none --camera free \
                --camera-frame body --camera-at "$camera_at" --look-at "$look_at" \
                --size 1280x720 --at 400 "$@"
        done < <(root_views "$suit")
    done
done

for faction in core:1 deep:2; do
    name="${faction%%:*}"
    team="${faction##*:}"
    while read -r view camera_at look_at; do
        "$V" --out "$out/$name/medium/$view" --ego-team "$team" --suit medium --suit-model mesh \
            --weapons sword,chaingun_s,disc_launcher_m,pistol,none,railgun --camera free \
            --camera-frame body --camera-at "$camera_at" --look-at "$look_at" --size 1280x720 \
            --do "switch:0@0" --at 400 "$@"
    done <<'VIEWS'
tube_upper 300,-850,1600 150,-150,1460
tube_lower 300,-850,1280 130,-130,1190
tube_above 120,-860,1900 130,-130,1400
VIEWS
done
