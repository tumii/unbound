#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Flying at 3 m: on the flat test floor (z = 0) the medium ego stands at the origin, a light suit
# (agent 1) starts 3 m up at y = 3 m and a heavy suit (agent 2) 7 m up at y = -3 m -- above the
# shadow's 6 m range. Both fall from their start height (nothing holds them up), so the shots are
# early: 0 ms (the state after the first tick, the start heights) and 300 ms (about half a metre
# lower). Front and side camera at 14 m, at 1280x720 and 1920x1080, once with `--suit-model mesh`
# and once with `--suit-model body`.
# Output: <out>/<model>_<size>/<camera>/.
# Correct (mesh): the ego has the dark, small disc under its feet; the light has a fainter, wider
# disc on the floor straight below it; the heavy has none; the flying suits are shaded like the
# standing one (lit side, darker underside). Correct (body): the unshaded picture, no disc anywhere.
# Wrong: a disc under the heavy, a disc in the air, the light's disc as dark as the ego's.
# Extra arguments after the output directory go to the scene viewer. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/suit_shading_b_flying"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
V=bazel-bin/tools/scene_viewer/scene_viewer

for model in mesh body; do
    for size in 1280x720 1920x1080; do
        for camera in front side; do
            light_at="y=3000,z=3000"
            heavy_at="y=-3000,z=7000"
            if [ "$camera" = side ]; then
                light_at="x=3000,z=3000"
                heavy_at="x=-3000,z=7000"
            fi
            "$V" \
                --out "$out/${model}_${size}/$camera" \
                --map flat \
                --suit medium \
                --agent "suit=light,$light_at" \
                --agent "suit=heavy,$heavy_at" \
                --camera "$camera" \
                --distance 14000 \
                --size "$size" \
                --suit-model "$model" \
                --at 0,300 \
                "$@"
        done
    done
done
