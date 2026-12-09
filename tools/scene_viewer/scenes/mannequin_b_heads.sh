#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The helmet shape, the eye orbs and the neck length -- each suit alone, standing, no gun (the
# strapped melee weapon only), shot from the front and the side at close range (1.5 m), at 1280x720
# and 1920x1080. Output: <out>/<suit>_<camera>_<size>/. Correct: a helmet (an ovoid with a jaw guard
# under it), not a bare head; a row of four glowing orbs at eye height on its front; a short neck
# between the jaw and the trapezius; the heavy's head no larger than the medium's although the body
# is. Wrong: a sphere head; orbs at the back or inside the helmet; a long or thin neck; the jaw
# floating off the helmet. Extra arguments after the output directory go to the scene viewer. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
# The script passes `--suit-model body` itself (the scene viewer defaults to mesh); a later
# `--suit-model` among the extra arguments overrides it.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/mannequin/mannequin_b_heads"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
for suit in light medium heavy; do
    for camera in front side; do
        for size in 1280x720 1920x1080; do
            bazel-bin/tools/scene_viewer/scene_viewer \
                --out "$out/${suit}_${camera}_${size}" \
                --suit "$suit" \
                --weapons sword,none,none,none,none,none \
                --camera "$camera" \
                --distance 1500 \
                --size "$size" \
                --at 100 \
                --suit-model body \
                "$@"
        done
    done
done
