#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# A lock on the corner hill's flank (scene_trace, `--map ubd_skatepark`, light then heavy): on the
# west flank at (180 m, 283 m), holding ski, forward and attach (ski + W in the game) and looking
# north along the face, the suit locks and rides level; it looks down the face at 1500 ms and up
# at the plateau at 2200 ms with forward still held, and releases forward at 3000 ms. Correct: the
# lock holds at one height through both looks; after the release it drops off the lock and skis
# down. Wrong: the lock drops when it looks away.
# expect: always agent0.ski_locked == 1 during 100..3000
# expect: always agent0.z in [182m, 183.5m] during 100..3000
# expect: never agent0.ski_locked == 1 during 3250..end
# expect: agent0.z@6000 < agent0.z@3000 - 20m
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
scene="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/$(basename "${BASH_SOURCE[0]}")"
if [[ -z "${SCENE_TRACE:-}" ]]; then
    cd "$(git rev-parse --show-toplevel)"
fi
trace="${SCENE_TRACE:-bazel-bin/tools/scene_viewer/scene_trace}"

for suit in light heavy; do
    args=(--map ubd_skatepark --suit "$suit" --spawn-xy 180000,283000 --until 6000
        --do "look:90,0@0,ski:6000@0,attach:3000@0,move:f:3000@0,look:180,-30@1500,look:0,30@2200")
    "$trace" --out /dev/null "${args[@]}" --expect "$scene" --verify-determinism
done
