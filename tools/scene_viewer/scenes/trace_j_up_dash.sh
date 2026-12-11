#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Upward dash from a hover (scene_trace, flat map, each suit): spawned 20 m up, hovering on jet
# alone, at 300 ms a dash straight up (up held on the dash tick), jet released. Correct: the suit
# rises roughly 3 m (light), 5 m (medium) and over 10 m (heavy) above the dash point before
# falling. Wrong: the heavy barely moves.
# expect[light]: max(agent0.z during 300..4000) - agent0.z@300 in [2.4m, 3.6m]
# expect[medium]: max(agent0.z during 300..4000) - agent0.z@300 in [4m, 6m]
# expect[heavy]: max(agent0.z during 300..4000) - agent0.z@300 > 10m
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
scene="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/$(basename "${BASH_SOURCE[0]}")"
if [[ -z "${SCENE_TRACE:-}" ]]; then
    cd "$(git rev-parse --show-toplevel)"
fi
trace="${SCENE_TRACE:-bazel-bin/tools/scene_viewer/scene_trace}"

for suit in light medium heavy; do
    args=(--map flat --suit "$suit" --spawn-xy 0,0,20000 --until 4000 --do "jet:300@0,thrust_z:u:20@290,dash@300")
    "$trace" --out /dev/null "${args[@]}" --expect "$scene" --expect-tag "$suit" --verify-determinism
done
