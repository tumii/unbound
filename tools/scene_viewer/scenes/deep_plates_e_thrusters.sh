#!/usr/bin/env bash
# PLAN-deep-plates, criteria 5a and 7 (thrusters): each suit jetting straight up (back, shoulder
# and boot thrusters fire) and idle, shot from the back and the side at 1280x720 and 1920x1080,
# 3 m away, with the default suit model (mesh); then the same jetting shot from the back with
# `--suit-model body` (thrusters exactly as before the plan). Output:
# <out>/<model>_<suit>_<size>_<state>/<camera>/.
# Correct (mesh): no thruster ball anywhere; every back-row nozzle a recessed ring under the pack,
# every shoulder nozzle a ring opening sideways on the pack's slanted side, every boot nozzle
# (medium, heavy) a ring at the rear of the shin; the glow a flat disc on each nozzle's floor and
# the flames leaving from it; nothing of a nozzle sticking out past the pack or the shin. Wrong: a
# glow sphere or a flame starting off a nozzle, a nozzle floating off the body, a shin plate
# overlapping its nozzle.
# Extra arguments after the output directory go to the scene viewer. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/deep_plates_e_thrusters}"
shift || true
V=bazel-bin/tools/scene_viewer/scene_viewer

for suit in light medium heavy; do
    for size in 1280x720 1920x1080; do
        for camera in back side; do
            "$V" --out "$out/mesh_${suit}_${size}_jet/$camera" --suit "$suit" --camera "$camera" \
                --distance 3000 --size "$size" --do "jet:800@0,thrust_z:u:800@0" --at 300 "$@"
            "$V" --out "$out/mesh_${suit}_${size}_idle/$camera" --suit "$suit" \
                --camera "$camera" --distance 3000 --size "$size" --at 100 "$@"
        done
    done
    "$V" --out "$out/body_${suit}_1280x720_jet/back" --suit "$suit" --camera back \
        --distance 3000 --size 1280x720 --suit-model body \
        --do "jet:800@0,thrust_z:u:800@0" --at 300 "$@"
done
