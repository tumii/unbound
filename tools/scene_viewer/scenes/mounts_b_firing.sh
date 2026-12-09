#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The yokes turning with firing and dark orbs. Every suit in mesh mode from the back and the side, 3
# m away, at 1280x720; each jet case held 800 ms from 0 and shot at 300 (idle at 100): up, down,
# forward, back, left, right (as thruster_orbs_a_fields.sh).
# Output: <out>/<suit>_<case>/<camera>/.
# Correct: every orb turns freely, its Y-fork turns with it (the fork's plane holds the strut and
# never crosses the orb's dish); no flame passes through a pan, strut, fork, socket or the pack;
# the same orbs fire as in `--suit-model body`. Wrong: a flame entering armour; a fork snapping
# round a firing orb (a dark orb pointing at its strut may snap). Extra arguments after the output
# directory go to the scene viewer. Run `bazel build //tools/scene_viewer` first; this only runs
# the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/compact-pods/mounts_b_firing"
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
    "right|jet:800@0,move:r:800@0"
)

for suit in light medium heavy; do
    for camera in back side; do
        common=(--suit "$suit" --suit-model mesh --camera "$camera" --distance 3000
            --size 1280x720)
        "$V" --out "$out/${suit}_idle/$camera" "${common[@]}" --at 100 "$@"
        for entry in "${cases[@]}"; do
            "$V" --out "$out/${suit}_${entry%%|*}/$camera" "${common[@]}" \
                --do "${entry#*|}" --at 300 "$@"
        done
    done
done
