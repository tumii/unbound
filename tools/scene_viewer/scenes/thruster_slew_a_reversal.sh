#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Thruster pods turning from jet up to jet down, mesh model, 1280x720: per faction (team 0 MERC,
# 1 CORE, 2 DEEP) a heavy from the side at 3 m, jetting up from 0 ms and reversing to jet down at
# 400 ms, shot at 380, 400, 410, 420, 430, 440, 460, 500 and 600 ms; plus close shots (1.2 m) from
# the side and from behind at 580, 590, 600, 610 and 620 ms, around the moment a turning pod's
# flame first lights.
# Output: <out>/<faction>/, <out>/<faction>_close_side/, <out>/<faction>_close_back/.
# Correct: from the 410 shot to about 600 the trunks and pods stand at intermediate angles between
# the jet-up and the jet-down pose; a pod firing at 400 whose jet-down axis also fires keeps its
# flame along its turning axis, and a pod that was dark lights only once aimed.
# Wrong: the complete jet-down pose already at 410; every flame gone while the pods turn. Extra
# arguments after the output directory go to the scene viewer. Run `bazel build
# //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/thruster_slew_a_reversal"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
V=bazel-bin/tools/scene_viewer/scene_viewer

for faction in merc:0 core:1 deep:2; do
    name="${faction%%:*}"
    team="${faction##*:}"
    "$V" --out "$out/$name" --ego-team "$team" --map flat --spawn-xy 0,0 --suit heavy \
        --camera side --distance 3000 --size 1280x720 --suit-model mesh \
        --do "jet:800@0,thrust_z:u:400@0,thrust_z:d:400@400" \
        --at 380,400,410,420,430,440,460,500,600 "$@"
    for camera in side back; do
        "$V" --out "$out/${name}_close_$camera" --ego-team "$team" --map flat --spawn-xy 0,0 \
            --suit heavy --camera "$camera" --distance 1200 --size 1280x720 --suit-model mesh \
            --do "jet:800@0,thrust_z:u:400@0,thrust_z:d:400@400" \
            --at 580,590,600,610,620 "$@"
    done
done
