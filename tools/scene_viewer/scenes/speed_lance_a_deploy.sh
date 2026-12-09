#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The speed lance held out and put away again, per suit. The ego carries the speed lance in its
# melee slot (`--weapons speed_lance --slot 0`, so the melee slot is current and `fire_hold` holds
# the lance out) and deploys it from 100 ms to 700 ms. Shots, for side, front and first person:
# 50 ms the grip on the left forearm rail, no lance; 200 ms the lance out: one thin white shaft from
# under the left arm, its last metre tapering to a point 3 m out on the view line (in first person
# on the image centre), three dark bands in the player colour just behind the taper, no swing trail
# and no grip box on the rail; 800 ms retracted, the grip back on the rail. `look_up` (side, view
# pitch 40 degrees, distance 9000 so the tip is in frame, 200 ms): the lance points up along the
# view. `2d` (200 ms): the shaft alone, a
# thin white quad about 3 m long toward the facing direction, no swing wedge. Wrong: a blade swing
# or trail on the deploy; the grip box on the rail while the lance is out; the tip off the image
# centre in first person; the bands lit while standing; the lance left drawn after the release. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary (run it outside
# the sandbox).
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/speed_lance_a"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
V=bazel-bin/tools/scene_viewer/scene_viewer
for suit in light medium heavy; do
    for camera in side front first; do
        "$V" --out "$out/$suit/$camera" --map flat --suit "$suit" --weapons speed_lance --slot 0 \
            --camera "$camera" --do "fire_hold:600@100" --at 50,200,800 --size 1280x720 "$@"
    done
    "$V" --out "$out/$suit/look_up" --map flat --suit "$suit" --weapons speed_lance --slot 0 \
        --camera side --distance 9000 --do "look:0,40@0,fire_hold:600@100" --at 200 --size 1280x720 "$@"
    "$V" --out "$out/$suit/2d" --map flat --suit "$suit" --weapons speed_lance --slot 0 \
        --backend 2d --do "fire_hold:600@100" --at 200 --size 1280x720 "$@"
done
