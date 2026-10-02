#!/usr/bin/env bash
# PLAN-thruster-pods, criteria 7 and 8: every suit in five jet cases and idle, shot from the back,
# the side and the top at 1280x720 and 1920x1080, 3 m away, with the default suit model (mesh).
# Cases: up (jet only), left (jet + move left), back_up (jet + move back + thrust up), forward
# (jet + move forward), down (jet + thrust down), idle (no action, frame 100). Every action is
# held 800 ms from 0; the jet frames are taken at 300. Output:
# <out>/<suit>_<size>_<case>/<camera>/.
# Correct: every pod a ball with a bell in a collar -- on the pack's top outer edges (light,
# medium), diagonally over the pack's top corners (heavy), under the pack (the heavy's raised
# set further back), on the shins' rear (medium, heavy) and the outer ankles (heavy); no glowing
# outlet hidden inside a ball; each firing pod's flame leaves its bell along the bell's axis; no
# flame through the suit's own pack, torso, head, legs or another pod. Flames past posed arms or
# weapons are out of scope. Wrong: a pod inside the pack or floating off it, a collar with no pod,
# a flame starting off a bell, both sides firing in the left case, a heavy top pod firing in the up
# case, mains or boots firing in the down case.
# Extra arguments after the output directory go to the scene viewer. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/thruster_pods_a}"
shift || true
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
