#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The stow and the grapple ready, mid detail (--suit-model body), 1280x720, from the side, every
# suit. The stow: the arm-slot railgun drawn at 0 (slot 5) and put away at 600 (slot 1), shot at
# 600, 680, 760, 840, 920 and 1000 ms across its 400 ms; level aim. The grapple: the launcher
# readied by holding the grapple key from 100 ms for 800 ms, shot at 100 and at five evenly spaced
# times up to the launcher's 500 ms spin-up (armSpinupNs(k_grapple)): 200, 300, 400, 500 and 600 ms.
# Loadouts as arm_layout_a_hang.sh.
# Output: <out>/<suit>/stow/ and <out>/<suit>/grapple/.
# Correct: the stow is the ready played backwards: the gun tips back over the shoulder and slides
# down the claws into its hang; the launcher readies along the same kind of path.
# Wrong: a jump, the gun or the launcher through the head, the pack or a stowed gun, the claws off
# the rail.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="generated/sv/arm-weapon-ready/arm_ready_b_stow_grapple"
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

for suit in light medium heavy; do
    "$V" --out "$out/$suit/stow" --suit "$suit" --suit-model body --arm-item weapon \
        --weapons "$(loadout "$suit")" --camera side --do "switch:5@0,switch:1@600" \
        --at 600,680,760,840,920,1000 --size 1280x720 "$@"
    "$V" --out "$out/$suit/grapple" --suit "$suit" --suit-model body --arm-item grapple \
        --weapons "$(loadout "$suit")" --camera side --do "throw_hold:800@100" \
        --at 100,200,300,400,500,600 --size 1280x720 "$@"
done
