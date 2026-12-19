#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The left support arm on both genders, full detail (--suit-model mesh), 1280x720: per suit one
# two-handed gun (light grenade launcher S, medium and heavy imploder M) alone in slot 1 (switch to
# slot 1 at 0), looking to pitch <p> at 0 and shot at 300, for <p> in -30, 0, 30; once more with
# the pistol at pitch 0. Cameras: the `side` (the body's right) and `front` presets, and two free
# cameras in the body frame ((right, forward, up) mm from the feet, H the chest height: 1300 light,
# 1450 medium, 1600 heavy): `left` at (-1400, 250, H) looking at (0, 250, H) on both genders, and
# `above` at (-500, 700, H + 1000) looking at (0, 150, H - 100) on the female only. Male first, then
# female. Output: <out>/<gender>/<suit>/<gun>/pitch<p>/<camera>/ (84 shots).
# Correct: the left hand under the fore-end (round the right hand on the pistol); the left elbow
# out to the side and a little forward, the upper arm passing outside the breasts on the female
# and outside the chest on the male; male and female arms in the same place.
# Wrong: a left upper arm or forearm through a breast or the chest; an elbow above the shoulder or
# pointing back; the left hand off the gun at these pitches. Extra arguments after the output
# directory go to the scene viewer. Run `bazel build //tools/scene_viewer` first; this only runs
# the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/female/female_e_support_arm"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
V=bazel-bin/tools/scene_viewer/scene_viewer

gun() {
    case "$1" in
        light) echo "grenade_launcher_s" ;;
        *) echo "imploder_m" ;;
    esac
}

chest() {
    case "$1" in
        light) echo 1300 ;;
        medium) echo 1450 ;;
        *) echo 1600 ;;
    esac
}

camera_args() {
    local camera="$1" h="$2"
    case "$camera" in
        left) echo "--camera free --camera-frame body --camera-at -1400,250,$h --look-at 0,250,$h" ;;
        above)
            echo "--camera free --camera-frame body --camera-at -500,700,$((h + 1000))" \
                "--look-at 0,150,$((h - 100))"
            ;;
        *) echo "--camera $camera" ;;
    esac
}

shot() {
    local gender="$1" suit="$2" weapon="$3" pitch="$4" camera="$5"
    shift 5
    local -a view
    read -r -a view <<<"$(camera_args "$camera" "$(chest "$suit")")"
    "$V" --out "$out/$gender/$suit/$weapon/pitch$pitch/$camera" --gender "$gender" \
        --suit "$suit" --suit-model mesh --weapons "sword,$weapon" "${view[@]}" \
        --do "switch:1@0,look:0,$pitch@0" --at 300 --size 1280x720 "$@"
}

for gender in male female; do
    for suit in light medium heavy; do
        cameras="side front left"
        if [[ "$gender" == female ]]; then cameras="$cameras above"; fi
        for camera in $cameras; do
            for pitch in -30 0 30; do
                shot "$gender" "$suit" "$(gun "$suit")" "$pitch" "$camera" "$@"
            done
            shot "$gender" "$suit" pistol 0 "$camera" "$@"
        done
    done
done
