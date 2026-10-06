#!/usr/bin/env bash
# PLAN-thruster-orbs, fields of fire and clipping: every suit from the back, the side and the top,
# 3 m away, mid detail (--suit-model body), at 1280x720 (developer rule: 720p only). Every action is held 800 ms
# from 0 and shot at 300 (idle at 100): idle, up, down, forward, back, left, back_up (the
# developer's case: on the light the mains fire down and the shoulder orbs forward),
# forward_left_down, look_down_up (view pitched -60 while jetting up). Leaning bodies, spawned in
# the air, held 1600 ms and shot at 1500: lean_forward, lean_left, lean_back_up. Plus `up` once with
# the mesh suit model. Output: <out>/<suit>_<size>_<case>/<camera>/.
# Correct: round orbs float free behind the lower back (the heavy's mains in two nested V's), over
# and behind the shoulders at chin height, at the heavy's waist inward of the shoulders and behind
# the ankles (medium, heavy); a firing orb's flame leaves its dish exactly against the thrust; a
# dark orb turns its dish the same way; idle dishes face down-back.
# Wrong: a flame through the suit, the pack or another orb; a flame not from a dish; a housing.
# Known (plan 2b): under lean some orbs go dark or a flame grazes an orb.
# Extra arguments after the output directory go to the scene viewer. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/thruster_orbs/thruster_orbs_a_fields}"
shift || true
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
