#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The mesh-mode pack ridge, each suit standing, 1280x720, mesh mode. Output:
# <out>/<suit>/<loadout>/<view>/ with loadout "bare" (`--weapons sword,none,none,none,none,none`,
# nothing stowed) and "default" (the suit's default loadout), views "back" (body-frame camera
# 2.5 m behind at 1.3 m), "side" (2.5 m to the right, level with the back) and "three_quarter"
# (behind, right and above).
# Correct on CORE and DEEP: one narrow rounded team-colour ridge along the upper spine, deepest high
# up, fading into the back at the stow floor, bare back either side; tubes grow from beside it. On
# CORE it is one solid with the chest, in the same rough skin; on DEEP it wears the plate mail, and
# on the medium and heavy three chevrons run down it, the heavy's crown bare above them. On MERC:
# the wide panel, cut at the stow floor, tubes leaving near its side edges. On all: the lower
# back is bare suit with the thruster roots; no shoulder wing, no cup at any orb or trunk.
# Wrong: a floating or buried tube root; a stowed gun through the ridge; a gap between ridge and
# back in the side view; a hole in the back; a square edge on the ridge; a tube leaving through the
# middle of MERC's panel; a slab below the lowest stow.
# Over-corrected: the ridge gone above the stows.
# Extra arguments after the output directory go to the scene viewer. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/pack_shell"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
V=bazel-bin/tools/scene_viewer/scene_viewer

views=(
    "back:0,-2500,1300:0,0,1300"
    "side:2500,-300,1300:0,-300,1300"
    "three_quarter:1800,-1800,1800:0,-200,1300"
)

for suit in light medium heavy; do
    for loadout in bare default; do
        weapons=()
        if [[ "$loadout" == bare ]]; then weapons=(--weapons "sword,none,none,none,none,none"); fi
        for view in "${views[@]}"; do
            IFS=: read -r name camera_at look_at <<<"$view"
            "$V" --out "$out/$suit/$loadout/$name" --suit "$suit" --suit-model mesh \
                "${weapons[@]}" --camera free --camera-frame body --camera-at "$camera_at" \
                --look-at "$look_at" --at 100 --size 1280x720 "$@"
        done
    done
done
