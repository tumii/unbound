#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# As arm_layout_b_fire.sh in high detail (--suit-model mesh): every suit draws the arm-slot railgun
# (switch to slot 5 at 0), looks to pitch <p> at 600 and is shot at 1400, for <p> in -89, -45, 0,
# 45, 89, from the side and the front, 1280x720; the heavy also draws the mortar on its left twin
# arm (slot 4). Output:
# <out>/<suit>_slot<n>/pitch<p>/<camera>/.
# Correct: sleeves stay round and seated between the joint balls at every pitch (nothing spins);
# the chamfered claws hold the rail; the lips glow thin at each sleeve end.
# Wrong: a sleeve gap or a sleeve poking past a joint ball; claws off the rail; a fallback
# primitive among the meshes.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/arm_mesh/arm_mesh_b_fire"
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
    slots="5"
    if [ "$suit" = heavy ]; then slots="5 4"; fi
    for slot in $slots; do
        for pitch in -89 -45 0 45 89; do
            for camera in side front; do
                "$V" --out "$out/${suit}_slot$slot/pitch$pitch/$camera" --suit "$suit" \
                    --suit-model mesh --arm-item weapon --weapons "$(loadout "$suit")" \
                    --camera "$camera" --do "switch:$slot@0,look:0,$pitch@600" --at 1400 \
                    --size 1280x720 "$@"
            done
        done
    done
done
