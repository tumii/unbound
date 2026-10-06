#!/usr/bin/env bash
# PLAN-arm-weapon-ready, art-critic scene: the ready of the arm guns sampled across its 400 ms
# duration, mid detail (--suit-model body), 1280x720: every suit looks to pitch <p> at 0 (<p> in
# -89, 0, 89) and draws the arm-slot railgun (switch to slot 5 at 100), shot at 100, 180, 260, 340,
# 420 and 500 ms (tau 0, 0.2, ..., 1), from the side, the back and the front. The heavy also draws
# the mortar on its left twin arm (slot 4 at 100), and runs the lockstep switch: the mortar drawn
# at 0, then slot 5 at 500, so the mortar stows while the railgun draws, shot at 500, 580, 660,
# 740, 820 and 900 ms. Loadouts as arm_layout_a_hang.sh.
# Output: <out>/<suit>/<case>/pitch<p>/<camera>/ (<case> slot5, slot4 or lockstep).
# Correct: the arm lifts the gun off the back, the gun tips forward over the right shoulder (heavy:
# its side of the head) while sliding forward through the claws, and settles at the aim; on the
# heavy's lockstep switch one gun stows while the other draws and they never touch.
# Wrong: a jump between frames, the gun through the head, the claws off the rail, the elbow
# flipping, a wide loop out to the side.
# Over-corrected: so slow or round-about that it reads as hesitant.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-generated/sv/arm-weapon-ready/arm_ready_a_sweep}"
shift || true
V=bazel-bin/tools/scene_viewer/scene_viewer

loadout() {
    case "$1" in
        light) echo "melee,pistol,chaingun_s,none,none,railgun" ;;
        medium) echo "melee,pistol,chaingun_s,disc_launcher_m,none,railgun" ;;
        heavy) echo "melee,shotgun,chaingun_s,disc_launcher_m,mortar,railgun" ;;
    esac
}

shoot() {
    local suit="$1" case_name="$2" pitch="$3" actions="$4" times="$5"
    shift 5
    for camera in side back front; do
        "$V" --out "$out/$suit/$case_name/pitch$pitch/$camera" --suit "$suit" \
            --suit-model body --arm-item weapon --weapons "$(loadout "$suit")" \
            --camera "$camera" --do "look:0,$pitch@0,$actions" --at "$times" \
            --size 1280x720 "$@"
    done
}

for suit in light medium heavy; do
    for pitch in -89 0 89; do
        shoot "$suit" slot5 "$pitch" "switch:5@100" "100,180,260,340,420,500" "$@"
        if [ "$suit" = heavy ]; then
            shoot "$suit" slot4 "$pitch" "switch:4@100" "100,180,260,340,420,500" "$@"
            shoot "$suit" lockstep "$pitch" "switch:4@0,switch:5@500" \
                "500,580,660,740,820,900" "$@"
        fi
    done
done
