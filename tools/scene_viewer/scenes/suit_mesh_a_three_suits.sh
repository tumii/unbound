#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Standing: the three suits side by side -- light (agent 1, 2.5 m to the suits' left), medium (the
# ego, centre) and heavy (agent 2, 2.5 m to the suits' right), all standing and facing +x, shot from
# the front, the side and the back (the side shot offsets them along x instead, 2.5 m ahead and
# behind, since the side camera looks along y), at 1280x720 and 1920x1080, once with `--suit-model
# mesh` and once with `--suit-model body` (for comparison).
# Output: <out>/<model>_<size>/<camera>/.
# Correct (mesh): a dark, smooth figure in the darkened body colour; no pack on the back (the
# thruster stalks and arm sockets only); the visor a hard-edged band in the effect colour standing
# out of the smooth head; the torso one continuous form from the shoulders to the hips, wider at the
# shoulders and hips than at the waist; the limbs tapering toward wrists and ankles; no gap at
# shoulders, elbows, hips or knees; hands, wrist laser box, thrusters, utility arm and weapons the
# same primitives as with body. Wrong: a part lit from the wrong side (inside-out), a gap or step at
# a joint, a pack slab, the visor in the dark undersuit tone, parts floating apart, left and right
# swapped.
# Extra arguments after the output directory go to the scene viewer. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/suit_mesh_a_three_suits"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
V=bazel-bin/tools/scene_viewer/scene_viewer

for model in mesh body; do
    for size in 1280x720 1920x1080; do
        for camera in front side back; do
            light_at="y=2500"
            heavy_at="y=-2500"
            if [ "$camera" = side ]; then
                light_at="x=2500"
                heavy_at="x=-2500"
            fi
            "$V" \
                --out "$out/${model}_${size}/$camera" \
                --map flat \
                --suit medium \
                --agent "suit=light,$light_at" \
                --agent "suit=heavy,$heavy_at" \
                --camera "$camera" \
                --distance 9000 \
                --size "$size" \
                --suit-model "$model" \
                --at 100 \
                "$@"
        done
    done
done
