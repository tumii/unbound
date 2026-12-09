#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The orb and its dish up close: every suit from behind, 1.2 m away, mid detail (--suit-model body),
# at 1280x720 (720p only): idle (shot at 100) and up (jet held 800 ms from 0, shot at 300). Output:
# <out>/<suit>_<size>_<case>/back/.
# Correct: each orb a ball with a spherical dish glowing faintly in the effect colour while dark and
# brightly, whitened, while firing; the flame leaves the dish floor no wider than the dish.
# Wrong: a cup, collar, nozzle disc or outlet sphere; a flat-floored cut-out; orbs of different
# sizes.
# Extra arguments after the output directory go to the scene viewer. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/thruster_orbs/thruster_orbs_b_close"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
V=bazel-bin/tools/scene_viewer/scene_viewer

for suit in light medium heavy; do
    for size in 1280x720; do
        common=(--suit "$suit" --suit-model body --camera back --distance 1200 --size "$size")
        "$V" --out "$out/${suit}_${size}_idle/back" "${common[@]}" --at 100 "$@"
        "$V" --out "$out/${suit}_${size}_up/back" "${common[@]}" --do "jet:800@0" --at 300 "$@"
    done
done
