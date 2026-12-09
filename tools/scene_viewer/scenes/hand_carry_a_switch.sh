#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The hand gun in its low carry while the arm slot's (or the heavy's large carrier's) gun is
# selected, mesh model, 1280x720, side camera 2.5 m out and first person. Per suit (light, medium,
# heavy) two passes:
# - long: the small or medium gun (slot 2) is drawn at 0, the rail (slot 5) at 300, the view turns
#   to 60 degrees down at 1200 and the gun is drawn back at 2000; the heavy also switches from the
#   rail to the mortar (slot 4) at 800.
# - side: the pistol (slot 1 on the light, slot 3 on the medium and heavy) is drawn at 0, the rail
#   at 300 and the pistol back at 1000.
# Loadouts: light `sword,pistol,impaler_s,none,none,railgun`, medium
# `sword,chaingun_s,impaler_m,pistol,none,railgun`, heavy the medium's plus `mortar` in slot 4; the
# arm item is the weapon (`--arm-item weapon`), so the rail can be selected.
# Output: <out>/<suit>/<pass>/<camera>/.
# Correct: the gun lowers into a low carry in front of the right hip, muzzle down, over about
# 150 ms while the rail comes up; it stays in the right hand with no tube reaching for it and the
# tubes at rest; the pistol's strap stays on the gun; the left hand points the laser with the rail
# and hangs ready with the mortar; the carry is not on screen in first person at a level look and
# comes into view looking down; switching back raises the gun to the aim in the normal draw time.
# Wrong: the gun flies to its stow or its forearm; the hand is empty while the gun floats; a pop at
# the start or end of the lower or the raise; the gun through the thigh at a level look; the rail
# through the carried gun; the arm straight and locked. Extra arguments after the output directory
# go to the scene viewer. Run `bazel build //tools/scene_viewer` first; this only runs the
# already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="generated/sv/hand_carry_a_switch"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
V=bazel-bin/tools/scene_viewer/scene_viewer

loadout() {
    case "$1" in
        light) echo "sword,pistol,impaler_s,none,none,railgun" ;;
        medium) echo "sword,chaingun_s,impaler_m,pistol,none,railgun" ;;
        heavy) echo "sword,chaingun_s,impaler_m,pistol,mortar,railgun" ;;
    esac
}

long_do() {
    case "$1" in
        light | medium) echo "switch:2@0,switch:5@300,look:0,-60@1200,switch:2@2000" ;;
        heavy) echo "switch:2@0,switch:5@300,switch:4@800,look:0,-60@1200,switch:2@2000" ;;
    esac
}

long_at() {
    case "$1" in
        heavy) echo "290,360,500,900,1100,1300,2060,2200" ;;
        *) echo "290,360,500,1100,1300,2060,2200" ;;
    esac
}

side_do() {
    case "$1" in
        light) echo "switch:1@0,switch:5@300,switch:1@1000" ;;
        *) echo "switch:3@0,switch:5@300,switch:3@1000" ;;
    esac
}

camera_flags() {
    case "$1" in
        side) echo "--camera side --distance 2500" ;;
        first) echo "--camera first" ;;
    esac
}

for suit in light medium heavy; do
    for camera in side first; do
        # shellcheck disable=SC2046
        "$V" --out "$out/$suit/long/$camera" --suit "$suit" --suit-model mesh \
            --weapons "$(loadout "$suit")" --arm-item weapon $(camera_flags "$camera") \
            --do "$(long_do "$suit")" --at "$(long_at "$suit")" --size 1280x720 "$@"
        # shellcheck disable=SC2046
        "$V" --out "$out/$suit/side/$camera" --suit "$suit" --suit-model mesh \
            --weapons "$(loadout "$suit")" --arm-item weapon $(camera_flags "$camera") \
            --do "$(side_do "$suit")" --at 290,360,500,1060,1200 \
            --size 1280x720 "$@"
    done
done
