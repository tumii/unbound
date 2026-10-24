#!/usr/bin/env bash
# The mesh-mode pack shell, each suit standing, 1280x720, mesh mode. Output:
# <out>/<suit>/<loadout>/<view>/ with loadout "bare" (`--weapons melee,none,none,none,none,none`,
# nothing stowed) and "default" (the suit's default loadout), views "back" (body-frame camera
# 2.5 m behind at 1.3 m), "side" (2.5 m to the right, level with the back) and "three_quarter"
# (behind, right and above).
# Correct: one team-colour pack on the back, joined to the body; from each top corner a wing
# reaches out to its shoulder orb, which sits in a cup; from behind each wing reads as one part
# with the pack (tubes and web, no bare antennae); the heavy's waist orbs sit in cups that grow out
# of the torso's sides; stowed guns lie clear of every wing.
# Wrong: an orb on bare tubes; a gun through a wing; a wing through the helmet or a resting arm; a
# cup covering the orb's glowing dish; holes or thin slivers in a wing.
# Over-corrected: wings as broad as the shoulders, a wing hiding the orb, a pack that reads as a
# cape.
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
