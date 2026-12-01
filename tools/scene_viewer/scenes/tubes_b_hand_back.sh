#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# ISSUE 26-11-16-18 Tube hand-over leftover: heavy specular blob
# The outgoing tube gun's hand-over to the left tube, each suit, 1280x720, mesh mode: the suit
# draws its small gun (slot 1) at 300 and puts it away at 800 (medium and heavy: switching to the
# medium gun, slot 2; light: switching to the sword, slot 0), all at the suit's 150 ms switch.
# The outgoing legs: the right hand 800 to 820, the left hand 820 to 885, the left tube 885 to
# 950. Output: <out>/<suit>/<view>/ with body-frame views "front_left", "left" and "back" (the
# heavy: "front_left", "left" and "back_right", framed 250 mm higher and further out so its helmet
# stays in frame, the back camera right of the mortar), each camera at least 1.8 m from the body
# axis.
# Correct: at 820 the left hand holds the gun's muzzle end in front of the chest; from 820 to 885
# it swings that end down to the left hip, the gun hanging below the hand; at 885 the left tube
# end is on the muzzle at about the height where the right hand takes a drawn gun; from 885 to
# 950 the tube carries the barrel-up gun back round the hip, turns it up from below into the stow
# plane (920 to 940) and pushes it forward onto its stow (940 to 950).
# Wrong: the muzzle above the shoulder, the left hand reaching above the shoulder, or the gun
# through the chest. Over-corrected: the gun's lower end through the thigh or the ground.
# Extra arguments after the output directory go to the scene viewer. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-generated/sv/tube-arms/tubes_b_hand_back}"
shift || true
V=bazel-bin/tools/scene_viewer/scene_viewer

loadout() {
    case "$1" in
        light) echo "sword,chaingun_s,pistol,none,none,railgun" ;;
        medium) echo "sword,chaingun_s,disc_launcher_m,pistol,none,railgun" ;;
        heavy) echo "sword,chaingun_s,disc_launcher_m,pistol,mortar,railgun" ;;
    esac
}

views_for() {
    case "$1" in
        heavy)
            echo "front_left:-1300,1300,1600:-150,0,1250"
            echo "left:-2100,200,1500:-150,0,1250"
            echo "back_right:700,-2000,1600:0,0,1250"
            ;;
        *)
            echo "front_left:-1300,1300,1300:-200,0,1000"
            echo "left:-1900,200,1100:-200,0,1000"
            echo "back:-300,-1900,1300:-100,0,1000"
            ;;
    esac
}

for suit in light medium heavy; do
    away=2
    if [ "$suit" = light ]; then away=0; fi
    while read -r view; do
        IFS=: read -r name camera_at look_at <<<"$view"
        "$V" --out "$out/$suit/$name" --suit "$suit" --suit-model mesh \
            --weapons "$(loadout "$suit")" --camera free --camera-frame body \
            --camera-at "$camera_at" --look-at "$look_at" \
            --do "switch:0@0,switch:1@300,switch:$away@800" \
            --at 790,810,820,840,860,880,900,920,940,960 --size 1280x720 "$@"
    done < <(views_for "$suit")
done
