#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The fidelity sheet: one mesh-model suit alone on the flat map at the origin, per faction (MERC
# team 0, CORE team 1, DEEP team 2), per suit (light, medium, heavy) and per mesh view (shaded,
# wireframe, clay), four shots at 100 ms, 1280x720: front, side and back at 3 m, and the head from
# the suit's left (`--camera free --camera-at -450,650,<h> --look-at 0,0,<h>`, so the held gun
# stays out of the chin and chest), with <h> 1615, 1790, 1965 mm for light, medium, heavy: 50 mm
# below the eye heights 1665, 1840, 2015 mm (`eye_up` in unbound/modelling/suit/suit_geometry.hpp).
# The wireframe view adds front and side at 1.2 m: at 3 m the body's edges merge into a pale
# silhouette, at 1.2 m the limbs show their triangles.
# Usage: fidelity_sheet.sh [out] [faction ...], factions merc, core, deep, default all three.
# Output: <out>/<faction>_<suit>/<shot>_<view>/100.png, <shot> one of front, side, back, head,
# and for the wireframe view also front_1200 and side_1200; 38 launches per faction.
# Correct: shaded pictures look like the game; the 3 m wireframe front, side and back shots show the
# body as a pale silhouette, while the 1.2 m wireframe shots and the head shot show the suit as pale
# triangle edges over the normal sky and ground, back faces hidden; clay pictures show the suit in one grey
# with a lit and a shaded side, no stripes, patterns or glow. Wrong: a wireframe picture with
# filled pale shapes (the device has no line fill); glow lines or scale patterns in a clay picture;
# a missing picture; the head shot framing the chest or empty sky. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/fidelity_sheet"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
factions=("$@")
if [ "${#factions[@]}" -eq 0 ]; then
    factions=(merc core deep)
fi
V=bazel-bin/tools/scene_viewer/scene_viewer

team_of() {
    case "$1" in
        merc) echo 0 ;;
        core) echo 1 ;;
        deep) echo 2 ;;
        *)
            echo "fidelity_sheet.sh: unknown faction '$1'" >&2
            exit 2
            ;;
    esac
}

head_height_of() {
    case "$1" in
        light) echo 1615 ;;
        medium) echo 1790 ;;
        heavy) echo 1965 ;;
    esac
}

for faction in "${factions[@]}"; do
    team="$(team_of "$faction")"
    for suit in light medium heavy; do
        h="$(head_height_of "$suit")"
        for view in shaded wireframe clay; do
            common=(
                --map flat
                --spawn-xy 0,0
                --suit "$suit"
                --ego-team "$team"
                --size 1280x720
                --suit-model mesh
                --mesh-view "$view"
                --at 100
            )
            for shot in front side back; do
                "$V" --out "$out/${faction}_${suit}/${shot}_${view}" "${common[@]}" \
                    --camera "$shot" --distance 3000
            done
            if [ "$view" = wireframe ]; then
                for shot in front side; do
                    "$V" --out "$out/${faction}_${suit}/${shot}_1200_${view}" "${common[@]}" \
                        --camera "$shot" --distance 1200
                done
            fi
            "$V" --out "$out/${faction}_${suit}/head_${view}" "${common[@]}" \
                --camera free --camera-at "-450,650,$h" --look-at "0,0,$h"
        done
    done
done
