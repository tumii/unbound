#!/usr/bin/env bash
# PLAN-utility-arm-layout, art-critic scene: the new hand-over key beside the right hip, mid
# detail (--suit-model body), 1280x720: every suit draws its side arm (slot 1) at 0 (the viewer
# may start on any slot), then switches to its small gun (slot 2) at 500, the
# medium and heavy also to their medium gun (slot 3), shot at 570 and 580 (either side of the half of
# the 150 ms switch; the viewer captures on 10 ms ticks only), from
# the front and the side. Loadouts as arm_layout_a_hang.sh. Output:
# <out>/<suit>_slot<n>/<camera>/.
# Correct: the gun hangs muzzle down beside the right hip, the grip toward the back, slightly
# ahead of the hip, outside the thigh; the medium gun comes to the right hip as well.
# Wrong: the gun inside the thigh or hip; the medium gun still going to the left flank.
# Not judged here: whether the hand reaches it naturally (step 5).
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-generated/sv/utility-arm-layout/arm_layout_c_handover}"
shift || true
V=bazel-bin/tools/scene_viewer/scene_viewer

loadout() {
    case "$1" in
        light) echo "melee,pistol,chaingun_s,none,none,railgun" ;;
        medium) echo "melee,pistol,chaingun_s,disc_launcher_m,none,railgun" ;;
        heavy) echo "melee,shotgun,chaingun_s,disc_launcher_m,mortar,railgun" ;;
    esac
}

for suit in light medium heavy; do
    slots="2"
    if [ "$suit" != light ]; then slots="2 3"; fi
    for slot in $slots; do
        for camera in front side; do
            "$V" --out "$out/${suit}_slot$slot/$camera" --suit "$suit" --suit-model body \
                --weapons "$(loadout "$suit")" --camera "$camera" --do "switch:1@0,switch:$slot@500" --at 570,580 \
                --size 1280x720 "$@"
        done
    done
done
