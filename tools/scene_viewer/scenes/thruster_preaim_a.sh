#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Thruster pre-aim, lit sweep and hover fan, mesh model, 1280x720, flat map: a CORE (team 1) agent
# of each suit (light, medium, heavy) in three runs.
# (a) side camera at 3 m: running forward from 0 ms, jet pressed at 600 ms; shots at 500, 590,
#     600, 610 and 620 ms.
#     Correct: before 600 the pods point back (and down where back is blocked), dark; flames on the
#     600 shot itself, with no visible turn. Wrong: the idle down-back pose while running, or a
#     dark 50-100 ms turn after the press.
# (b) back camera at 3 m: jetting up, strafing right from 0 ms and left from 500 ms; shots at 490,
#     500, 510, 520, 530, 560 and 600 ms.
#     Correct: the flames sweep across from the right-strafe side to the left without going out.
#     Wrong: all flames vanish for a moment. Over-corrected: the flames jump at once to the new
#     side.
# (c) back camera at 3 m: a jump at 0 ms, then jet with no direction from 100 ms; shots at 1500
#     and 2000 ms.
#     Correct: once nearly still, a symmetric fan: shoulders up-out, waist (heavy) straight out,
#     mains fanned (light a V, heavy four angles), feet down-out (heavy: inner feet down-in), flames
#     on all. Wrong: one column straight down, or the fan while still moving fast.
# Output: <out>/<suit>/<run>/. Extra arguments after the output directory go to the scene viewer.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/thruster_preaim_a"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
V=bazel-bin/tools/scene_viewer/scene_viewer

for suit in light medium heavy; do
    common=(--ego-team 1 --map flat --spawn-xy 0,0 --suit "$suit" --size 1280x720
        --suit-model mesh --distance 3000)
    "$V" --out "$out/$suit/a" "${common[@]}" --camera side \
        --do "move:f:1000@0,jet:400@600" --at 500,590,600,610,620 "$@"
    "$V" --out "$out/$suit/b" "${common[@]}" --camera back \
        --do "jet:1200@0,thrust_z:u:1200@0,move:r:500@0,move:l:700@500" \
        --at 490,500,510,520,530,560,600 "$@"
    "$V" --out "$out/$suit/c" "${common[@]}" --camera back \
        --do "jump@0,jet:2000@100" --at 1500,2000 "$@"
done
