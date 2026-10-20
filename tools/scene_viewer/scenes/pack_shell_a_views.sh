#!/usr/bin/env bash
# The mesh-mode pack shell, each suit standing, 1280x720, mesh mode. Output:
# <out>/<suit>/<loadout>/<view>/ with loadout "bare" (`--weapons melee,none,none,none,none,none`,
# nothing stowed) and "default" (the suit's default loadout), views "back" (body-frame camera
# 2.5 m behind at 1.3 m), "side" (2.5 m to the right, level with the back) and "three_quarter"
# (behind, right and above).
# Correct: one smooth team-colour shell on the back with no gap to the body, C-shaped from the side;
# a boss under the arm socket at the top (light, medium); a thin spine where the guns lie, the guns
# just behind it; cowls half-covering the main orbs at the lower edge, the orbs visibly in their
# cavities; each shoulder orb on an L-bracket from the pack's top corner (light, medium: the elbow
# beside the orb; heavy: the elbow just outboard of the arm root, a groove under the orb).
# Wrong: the pack floating off the back; a stowed gun inside the shell; an orb inside a cowl; a
# bracket through the helmet or an arm at rest; holes or thin slivers. Over-corrected: a thick slab
# or coffin pack, cowls hiding the orbs, brackets as thick as the arm.
# Extra arguments after the output directory go to the scene viewer. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/pack_shell}"
shift || true
V=bazel-bin/tools/scene_viewer/scene_viewer

views=(
    "back:0,-2500,1300:0,0,1300"
    "side:2500,-300,1300:0,-300,1300"
    "three_quarter:1800,-1800,1800:0,-200,1300"
)

for suit in light medium heavy; do
    for loadout in bare default; do
        weapons=()
        if [[ "$loadout" == bare ]]; then weapons=(--weapons "melee,none,none,none,none,none"); fi
        for view in "${views[@]}"; do
            IFS=: read -r name camera_at look_at <<<"$view"
            "$V" --out "$out/$suit/$loadout/$name" --suit "$suit" --suit-model mesh \
                "${weapons[@]}" --camera free --camera-frame body --camera-at "$camera_at" \
                --look-at "$look_at" --at 100 --size 1280x720 "$@"
        done
    done
done
