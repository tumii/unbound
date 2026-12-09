#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Every suit in five jet cases and idle, shot from the back, the side and the top at 1280x720 and
# 1920x1080, 3 m away, with the default suit model (mesh). Cases: up (jet only), left (jet + move
# left), back_up (jet + move back + thrust up), forward (jet + move forward), down (jet + thrust
# down), idle (no action, frame 100). Every action is held 800 ms from 0; the jet frames are taken
# at 300. Output:
# <out>/<suit>_<size>_<case>/<camera>/.
# The same shots against the orbs and the swivel rule.
# Correct: every pod a round orb on its trunk, its glowing cut-out turned away from the thrust
# and the flame leaving the cut-out; the single shoulder pods (light, medium) and the heavy's flank
# pods outboard of the ridge, firing straight down past the pack and legs in the up
# case; the heavy's top pods at the top of the back; mains on the lower back (the heavy's raised
# set further back); boot pods on the shins' rear (medium, heavy) and the outer ankles (heavy). In
# back_up the mains fire down (down-forward where clear) and the shoulder pods forward-down, both
# firing. A pod whose nearest clear direction is beyond the 60-degree cone stays dark at its rest
# axis. No flame through the suit's pack, torso or head; a flame brushing an edge, a limb or armour
# is accepted. Flames past posed arms or weapons are out of scope.
# Wrong: a pod inside the pack ridge, a pod with no trunk, a flame not from a cut-out, a
# shoulder pod firing into the pack on a sideways (left) jet, both shoulder (or flank) pods firing
# in the left case.
# Over-corrected: so many pods dark that the jetting suit no longer reads as jetting.
# Extra arguments after the output directory go to the scene viewer. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/thruster_pods_a"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
V=bazel-bin/tools/scene_viewer/scene_viewer

cases=(
    "up|jet:800@0"
    "left|jet:800@0,move:l:800@0"
    "back_up|jet:800@0,move:b:800@0,thrust_z:u:800@0"
    "forward|jet:800@0,move:f:800@0"
    "down|jet:800@0,thrust_z:d:800@0"
)

for suit in light medium heavy; do
    for size in 1280x720 1920x1080; do
        for camera in back side top; do
            for entry in "${cases[@]}"; do
                name="${entry%%|*}"
                actions="${entry#*|}"
                "$V" --out "$out/${suit}_${size}_${name}/$camera" --suit "$suit" \
                    --camera "$camera" --distance 3000 --size "$size" --do "$actions" --at 300 "$@"
            done
            "$V" --out "$out/${suit}_${size}_idle/$camera" --suit "$suit" --camera "$camera" \
                --distance 3000 --size "$size" --at 100 "$@"
        done
    done
done

# The heavy's left case from the top at 2 m.
for size in 1280x720 1920x1080; do
    "$V" --out "$out/heavy_${size}_left/top_close" --suit heavy --camera top --distance 2000 \
        --size "$size" --do "jet:800@0,move:l:800@0" --at 300 "$@"
done
# The heavy's left case from behind and the side at 1.5 m, melee slot only.
for camera in back side; do
    "$V" --out "$out/heavy_1920x1080_left/${camera}_close" --suit heavy \
        --weapons sword,none,none,none,none,none --camera "$camera" --distance 1500 \
        --size 1920x1080 --do "jet:800@0,move:l:800@0" --at 300 "$@"
done
