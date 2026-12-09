#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The proportions of the three mannequins side by side -- light (agent 1, 2.5 m to the suits' left),
# medium (the ego, centre) and heavy (agent 2, 2.5 m to the suits' right), all standing, facing +x,
# no gun (only the strapped melee weapon, the one slot the scene viewer cannot leave empty), shot
# from the front, the side and the back (the side shot offsets them along x instead, since the side
# camera looks along y), at 1280x720 and 1920x1080. Output: <out>/<camera>_<size>/. Correct:
# helmeted mannequins with a jaw guard and four glowing orbs at eye height facing forward; a short
# neck framed by trapezius; a V-shaped chest, abdomen and pelvis in the team colour; ball joints and
# ball hands in the player colour; the light reads lean, the medium muscular, the heavy massive with
# a short thick neck; the feet on the ground. Wrong: a long or thin neck, a head as wide as the
# shoulders, orbs at the back, feet sunk in or floating, left and right swapped. Extra arguments
# after the output directory go to the scene viewer (`--suit-model capsule` or `mesh` for the other
# models). Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
# The script passes `--suit-model body` itself (the scene viewer defaults to mesh); a later
# `--suit-model` among the extra arguments overrides it.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/mannequin/mannequin_a_lineup"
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
    for size in 1280x720 1920x1080; do
        "$V" \
            --out "$out/${camera}_${size}" \
            --map flat \
            --suit medium \
            --agent "suit=light,$light_at" \
            --agent "suit=heavy,$heavy_at" \
            --weapons sword,none,none,none,none,none \
            --camera "$camera" \
            --distance 9000 \
            --size "$size" \
            --at 100 \
            --suit-model body \
            "$@"
    done
done
