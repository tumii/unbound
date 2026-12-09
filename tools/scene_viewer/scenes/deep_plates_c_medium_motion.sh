#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Moving: the medium suit with the default suit model (mesh) at 1280x720 and 1920x1080. Output:
# <out>/<shot>_<size>/<camera>/.
# - stride: walking forward from 200 ms, side camera, shots at 150 (standing) and 400, 550, 700,
#   850 ms (mid-stride).
# - look_up: the look raised to +89 degrees at 200 ms, side camera, shots at 150 and 600 ms.
# - handover: the pistol drawn at 100 ms, then the small chaingun (switch:2) at 400 ms, side and
#   front cameras, shots through the hand-over at 350, 440, 470, 480, 510 and 550 ms.
# - crouch: skiing on the ground from 200 ms (the body crouches on skis), side camera, shots at
#   150 and 700 ms.
# Correct: every band stays on its side of its limb through the stride, the hand-over and the crouch
# (the forearm plates on the outer forearm, the shin plates on the front of the shin, the shin
# nozzle at its rear); plates stay attached; held guns, stows and carrier arms show no intersection
# with the body they would not have without plates. Wrong: a band turning around its limb; a plate
# leaving its limb; a gun or carrier arm passing through a plate that the body model would not pass
# through. Extra arguments after the output directory go to the scene viewer. Run `bazel build
# //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/deep_plates_c_medium_motion"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
V=bazel-bin/tools/scene_viewer/scene_viewer

for size in 1280x720 1920x1080; do
    "$V" --out "$out/stride_${size}/side" --suit medium --camera side --distance 3500 \
        --size "$size" --do "move:f:800@200" --at 150,400,550,700,850 "$@"
    "$V" --out "$out/look_up_${size}/side" --suit medium --camera side --distance 3500 \
        --size "$size" --do "look:0,89@200" --at 150,600 "$@"
    for camera in side front; do
        "$V" --out "$out/handover_${size}/$camera" --suit medium --camera "$camera" \
            --distance 3500 --size "$size" --do "switch:1@100,switch:2@400" \
            --at 350,440,470,480,510,550 "$@"
    done
    "$V" --out "$out/crouch_${size}/side" --suit medium --camera side --distance 3500 \
        --size "$size" --do "ski:800@200" --at 150,700 "$@"
done
