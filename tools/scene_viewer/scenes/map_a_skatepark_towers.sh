#!/usr/bin/env bash
# ISSUE 26-10-30-01 Suit's legs sink into the flag stand
# P-MAP-22 Skatepark towers, team 2's tower at y = 450 m (flag at z = 200 m in the tunnel, roof at z
# = 216 m, an 8 m square shaft from the roof to the flag). up/: free camera at the flag looking up:
# grey sky through the shaft. down/: on the roof looking down the shaft at the flag. drop/:
# `--spawn-xy` at z = 225 m over the shaft, with `--flags`, the ego falls and lands at the flag:
# mid-fall at 2200 ms, at rest at 2600 ms; `scene_trace` shows z 200000 at rest.
# Wrong: the shaft closed, sky at the bottom, or the ego stopping on the roof.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/map_a_skatepark_towers}"
V=bazel-bin/tools/scene_viewer/scene_viewer
"$V" \
    --out "$out/up" \
    --map skatepark \
    --spawn-xy 0,450000 \
    --camera free \
    --camera-frame world \
    --camera-at 0,449000,202000 \
    --look-at 0,450000,216000 \
    --size 1280x720 \
    --at 100
"$V" \
    --out "$out/down" \
    --map skatepark \
    --spawn-xy 0,450000 \
    --camera free \
    --camera-frame world \
    --camera-at 0,449000,220000 \
    --look-at 0,450000,200000 \
    --size 1280x720 \
    --at 100
"$V" \
    --out "$out/drop" \
    --map skatepark \
    --flags \
    --spawn-xy 0,450000,225000 \
    --camera free \
    --camera-frame world \
    --camera-at 3000,446000,203000 \
    --look-at 0,450000,200000 \
    --size 1280x720 \
    --at 2200,2600
