#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The three suit bodies side by side -- light (agent 1, 2.5 m to the suits' left), medium (the ego,
# centre) and heavy (agent 2, 2.5 m to the suits' right), all standing and facing +x, shot from the
# front, the side and the back (the side shot offsets them along x instead, 2.5 m ahead and behind,
# since the side camera looks along y). Correct: a head with a visor facing forward, neck, chest and
# abdomen blocks, a
# backpack ridge, two-segment arms with the forearms pointing forward, two-segment legs on block
# feet; the three read clearly different in bulk; thrusters at the backpack bottom, behind the
# shoulders and (medium/heavy) on the shins; the utility arm starting at the top of the backpack.
# Wrong: parts floating apart, left and right swapped, the visor facing backward, feet below the
# ground. Extra arguments pass through to scene_viewer, e.g. `--suit-model capsule` for the
# low-fidelity comparison.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/body_a_three_suits"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
V=bazel-bin/tools/scene_viewer/scene_viewer

for camera in front side back; do
    light_at="y=2500"
    heavy_at="y=-2500"
    if [ "$camera" = side ]; then
        light_at="x=2500"
        heavy_at="x=-2500"
    fi
    "$V" \
        --out "$out/$camera" \
        --map flat \
        --suit medium \
        --agent "suit=light,$light_at" \
        --agent "suit=heavy,$heavy_at" \
        --camera "$camera" \
        --distance 9000 \
        --size 1280x720 \
        --at 100 \
        "$@"
done
