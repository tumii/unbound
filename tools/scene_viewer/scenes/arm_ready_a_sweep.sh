#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The ready of the arm guns sampled across its 400 ms duration, mid detail (--suit-model body),
# 1280x720: every suit looks to pitch <p> at 0 (<p> in -89, -60, 0, 60, 89) and first switches to the
# hand-held small gun (slot 2 at 0, so no robot-carried gun is drawn; the default loadout's current
# slot may be the heavy's mortar), then draws the arm-slot railgun (slot 5 at 400), shot at 400,
# 480, 560, 640, 720 and 800 ms (tau 0, 0.2, ..., 1), from the side, the back and the front. The
# heavy also draws the mortar on its left twin arm from its hang (slot 4 at 400, same shots), and
# runs the lockstep switch: the mortar drawn at 100, then slot 5 at 600, so the mortar stows while
# the railgun draws, shot at 600, 680, 760, 840, 920 and 1000 ms. Loadouts as arm_layout_a_hang.sh.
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

out="generated/sv/arm-weapon-ready/arm_ready_a_sweep"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
V=bazel-bin/tools/scene_viewer/scene_viewer

loadout() {
    case "$1" in
        light) echo "sword,pistol,chaingun_s,none,none,railgun" ;;
        medium) echo "sword,pistol,chaingun_s,disc_launcher_m,none,railgun" ;;
        heavy) echo "sword,shotgun,chaingun_s,disc_launcher_m,mortar,railgun" ;;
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
    for pitch in -89 -60 0 60 89; do
        shoot "$suit" slot5 "$pitch" "switch:2@0,switch:5@400" "400,480,560,640,720,800" "$@"
        if [ "$suit" = heavy ]; then
            shoot "$suit" slot4 "$pitch" "switch:2@0,switch:4@400" "400,480,560,640,720,800" "$@"
            shoot "$suit" lockstep "$pitch" "switch:2@0,switch:4@100,switch:5@600" \
                "600,680,760,840,920,1000" "$@"
        fi
    done
done
