#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# ISSUE 26-10-30-01 Suit's legs sink into the flag stand
# P-MAP-22 Skatepark towers, team 2's tower at y = 298 m (flag at z = 150 m in the tunnel, roof at z
# = 166 m, an 8 m square shaft from the roof to the flag). up/: free camera at the flag looking up:
# grey sky through the shaft. down/: on the roof looking down the shaft at the flag. drop/:
# `--spawn-xy` at z = 175 m over the shaft, with `--flags`, the ego falls and lands at the flag:
# mid-fall at 2200 ms, at rest at 2600 ms; z 150000 at rest is expected.
# Wrong: the shaft closed, sky at the bottom, or the ego stopping on the roof.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/map_a_skatepark_towers}"
V=bazel-bin/tools/scene_viewer/scene_viewer
"$V" \
    --out "$out/up" \
    --map ubd_skatepark \
    --spawn-xy 0,298000 \
    --camera free \
    --camera-frame world \
    --camera-at 0,297000,152000 \
    --look-at 0,298000,166000 \
    --size 1280x720 \
    --at 100
"$V" \
    --out "$out/down" \
    --map ubd_skatepark \
    --spawn-xy 0,298000 \
    --camera free \
    --camera-frame world \
    --camera-at 0,297000,170000 \
    --look-at 0,298000,150000 \
    --size 1280x720 \
    --at 100
"$V" \
    --out "$out/drop" \
    --map ubd_skatepark \
    --flags \
    --spawn-xy 0,298000,175000 \
    --camera free \
    --camera-frame world \
    --camera-at 3000,294000,153000 \
    --look-at 0,298000,150000 \
    --size 1280x720 \
    --at 2200,2600
