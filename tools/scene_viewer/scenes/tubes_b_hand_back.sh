#!/usr/bin/env bash
# ISSUE 26-11-16-18 Tube hand-over leftovers: heavy specular blob, scene framing
# The outgoing tube gun's hand-over to the left tube, each suit, 1280x720, mesh mode: the suit
# draws its small gun (slot 1) at 300 and puts it away at 800 (medium and heavy: switching to the
# medium gun, slot 2; light: switching to the sword, slot 0), all at the suit's 150 ms switch.
# The outgoing legs: the right hand 800 to 820, the left hand 820 to 900, the left tube 900 to
# 950. Output: <out>/<suit>/<view>/ with body-frame views "front_left", "left" and "back", each
# camera at least 1.8 m from the body axis.
# Correct: at 820 the left hand holds the gun's muzzle end in front of the chest; from 820 to 900
# it swings that end down to the left hip, the gun hanging below the hand; at 900 the left tube
# end is on the muzzle at about the height where the right hand takes a drawn gun; from 900 to
# 950 the tube swings the gun into its stow.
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

views=(
    "front_left:-1300,1300,1300:-200,0,1000"
    "left:-1900,200,1100:-200,0,1000"
    "back:-300,-1900,1300:-100,0,1000"
)

for suit in light medium heavy; do
    away=2
    if [ "$suit" = light ]; then away=0; fi
    for view in "${views[@]}"; do
        IFS=: read -r name camera_at look_at <<<"$view"
        "$V" --out "$out/$suit/$name" --suit "$suit" --suit-model mesh \
            --weapons "$(loadout "$suit")" --camera free --camera-frame body \
            --camera-at "$camera_at" --look-at "$look_at" \
            --do "switch:0@0,switch:1@300,switch:$away@800" \
            --at 790,810,820,840,860,880,900,920,940,960 --size 1280x720 "$@"
    done
done
