#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The body leaning on foot, mesh model, 1280x720, flat map, 4 m: per suit (light, medium, heavy) a
# run forward from the side, a strafe right then left from the back, and a run backward from the
# side.
# Output: <out>/<suit>/<shot>/.
# Correct: the body tilts into the run and tilts harder for a moment at every start and reversal,
# hips and legs out behind the push, head and shoulders in place, feet flat on the ground. Wrong:
# feet floating or sunk, a foot sliding during a lean, the body snapping between leans, the knees
# collapsing into a squat at every reversal. Over-corrected: a run that looks like falling forward.
# Extra arguments after the output directory go to the scene viewer. Run `bazel build
# //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/ground_lean_a_run_and_strafe"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
V=bazel-bin/tools/scene_viewer/scene_viewer

for suit in light medium heavy; do
    common=(--map flat --spawn-xy 0,0 --size 1280x720 --suit-model mesh --distance 4000
        --suit "$suit")
    "$V" --out "$out/$suit/run" "${common[@]}" --camera side \
        --do "move:f:1500@0" --at 100,200,300,500,1000,1400 "$@"
    "$V" --out "$out/$suit/strafe" "${common[@]}" --camera back \
        --do "move:r:800@0,move:l:800@800" --at 400,700,800,850,900,1000,1200,1500 "$@"
    "$V" --out "$out/$suit/back" "${common[@]}" --camera side \
        --do "move:b:1200@0" --at 200,600,1000 "$@"
done
