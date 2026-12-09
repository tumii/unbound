#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The chest-borne orbs and their mounts in the bent look-pitch poses. Every suit in mesh mode from
# the side, 3 m away, at 1280x720: view pitch -89 and +89, each jetting down and back (held 800 ms
# from 0, shot at 300). Output: <out>/<suit>_<pitch>_<case>/.
# Correct: the orbs ride the bent torso with their pans, struts and forks; no flame passes through
# a pan, strut, fork, socket or the pack. Wrong: a flame entering armour or a mount.
# Extra arguments after the output directory go to the scene viewer. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/compact-pods/mounts_d_bend"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
V=bazel-bin/tools/scene_viewer/scene_viewer

pitches=("down|-89" "up|89")
cases=(
    "jet_down|jet:800@0,thrust_z:d:800@0"
    "jet_back|jet:800@0,move:b:800@0"
)

for suit in light medium heavy; do
    for pitch in "${pitches[@]}"; do
        for entry in "${cases[@]}"; do
            "$V" --out "$out/${suit}_${pitch%%|*}_${entry%%|*}" --suit "$suit" --suit-model mesh \
                --camera side --distance 3000 --size 1280x720 \
                --do "look:0,${pitch#*|}@0,${entry#*|}" --at 300 "$@"
        done
    done
done
