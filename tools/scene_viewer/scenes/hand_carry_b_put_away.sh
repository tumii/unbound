#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The kept hand gun put away from its low carry when another hand gun is drawn, mesh model,
# 1280x720, side camera 2.5 m out and first person. Per suit (light, medium, heavy) two passes:
# - tube: the small or medium gun (slot 2) is drawn at 0, the rail (slot 5) at 300 and slot 1 at
#   1000 (the light's pistol, the medium's and heavy's small chaingun).
# - side: the pistol (slot 1 on the light, slot 3 on the medium and heavy) is drawn at 0, the rail
#   at 300 and another slot at 1000 (slot 2 on the light, slot 1 on the medium and heavy).
# Loadouts: light `sword,pistol,impaler_s,none,none,railgun`, medium
# `sword,chaingun_s,impaler_m,pistol,none,railgun`, heavy the medium's plus `mortar` in slot 4; the
# arm item is the weapon (`--arm-item weapon`), so the rail can be selected.
# Output: <out>/<suit>/<pass>/<camera>/.
# Correct: at 1000 the carried gun leaves the carry toward the left hand in front of the chest and
# goes to its stow on the usual put-away path, the left tube taking it; the pistol swings back onto
# the forearm from the carry; the new gun draws as usual; all within the usual switch time.
# Wrong: the carried gun jumps to the aim or to its stow at the switch tick; it passes through the
# body on its first leg; the right hand is empty while the gun moves; a raise to the aim before the
# put-away. Extra arguments after the output directory go to the scene viewer. Run `bazel build
# //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="generated/sv/hand_carry_b_put_away"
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

side_do() {
    case "$1" in
        light) echo "switch:1@0,switch:5@300,switch:2@1000" ;;
        *) echo "switch:3@0,switch:5@300,switch:1@1000" ;;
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
        "$V" --out "$out/$suit/tube/$camera" --suit "$suit" --suit-model mesh \
            --weapons "$(loadout "$suit")" --arm-item weapon $(camera_flags "$camera") \
            --do "switch:2@0,switch:5@300,switch:1@1000" \
            --at 990,1010,1020,1060,1100,1160,1300 --size 1280x720 "$@"
        # shellcheck disable=SC2046
        "$V" --out "$out/$suit/side/$camera" --suit "$suit" --suit-model mesh \
            --weapons "$(loadout "$suit")" --arm-item weapon $(camera_flags "$camera") \
            --do "$(side_do "$suit")" --at 990,1010,1040,1080,1160,1300 \
            --size 1280x720 "$@"
    done
done
