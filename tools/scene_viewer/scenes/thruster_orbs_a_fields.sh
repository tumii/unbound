#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Fields of fire and clipping: every suit from the back, the side and the top, 3 m away, mid detail
# (--suit-model body), at 1280x720 (720p only). Every action is held 800 ms from 0 and shot at 300
# (idle at 100): idle, up, down, forward, back, left, back_up (on the light the mains fire down and
# the shoulder orbs forward), forward_left_down, look_down_up (view pitched -60 while jetting up).
# ISSUE 26-10-10-03 the lean cases show no lean (see the issue).
# Leaning bodies, spawned in the air, held 1600 ms and shot at 1500: lean_forward, lean_left,
# lean_back_up. Plus `up` once with the mesh suit model. Output:
# <out>/<suit>_<size>_<case>/<camera>/.
# Correct: every suit's bottom-row mains sit at belt height behind the pack's lower edge (the orb's
# top level with the top of the hips), never below the buttocks; on a sideways jet (`left`) the
# outermost bottom main and the shoulder of the far side both fire straight out. Light: two mains
# side by side, a shoulder orb behind each shoulder and clear above it. Medium: adds a pair up and
# outward of the mains and a bare heel orb set into each boot's back-bottom outer corner. Heavy: four mains in a row, a
# pair up and out, a pair behind and above between them, a waist orb on each flank, and two bare
# heel orbs side by side in each boot's back-bottom corners. Every flame leaves its dish and passes no orb, the body (arms
# excepted) or a stowed gun; straight up the shoulder flames clear the shoulders, straight down
# they pass beside the stows; on the heavy `back` the shoulder and waist orbs fire forward and the heel orbs fire back,
# down or out. Expected until the boots are carved: a heel flame may start inside the boot.
# Wrong: a flame through another orb, the torso, a leg or a stowed gun; a trunk on a heel orb; mains hanging below
# the buttocks; a sideways jet with only one flame; orbs of different sizes.
# Known: on the medium the small stowed gun may sit inside the medium stowed gun; under lean some
# orbs go dark. Extra arguments after the output
# directory go to the scene viewer. Run `bazel build //tools/scene_viewer` first; this only runs the
# already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/thruster_orbs/thruster_orbs_a_fields"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
V=bazel-bin/tools/scene_viewer/scene_viewer

cases=(
    "up|jet:800@0"
    "down|jet:800@0,thrust_z:d:800@0"
    "forward|jet:800@0,move:f:800@0"
    "back|jet:800@0,move:b:800@0"
    "left|jet:800@0,move:l:800@0"
    "back_up|jet:800@0,move:b:800@0,thrust_z:u:800@0"
    "forward_left_down|jet:800@0,move:f:800@0,move:l:800@0,thrust_z:d:800@0"
    "look_down_up|look:0,-60@0,jet:800@0"
)
leans=(
    "lean_forward|jet:1600@0,move:f:1600@0"
    "lean_left|jet:1600@0,move:l:1600@0"
    "lean_back_up|jet:1600@0,move:b:1600@0,thrust_z:u:1600@0"
)

for suit in light medium heavy; do
    for size in 1280x720; do
        for camera in back side top; do
            common=(--suit "$suit" --suit-model body --camera "$camera" --distance 3000
                --size "$size")
            "$V" --out "$out/${suit}_${size}_idle/$camera" "${common[@]}" --at 100 "$@"
            for entry in "${cases[@]}"; do
                "$V" --out "$out/${suit}_${size}_${entry%%|*}/$camera" "${common[@]}" \
                    --do "${entry#*|}" --at 300 "$@"
            done
            for entry in "${leans[@]}"; do
                "$V" --out "$out/${suit}_${size}_${entry%%|*}/$camera" "${common[@]}" \
                    --spawn air --do "${entry#*|}" --at 1500 "$@"
            done
            "$V" --out "$out/${suit}_${size}_up_mesh/$camera" --suit "$suit" --suit-model mesh \
                --camera "$camera" --distance 3000 --size "$size" --do "jet:800@0" --at 300 "$@"
        done
    done
done
