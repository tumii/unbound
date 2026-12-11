#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Hover endurance (scene_trace, flat map, each suit): spawned 20 m up at rest, jet alone held.
# Correct: the suit hangs still until its energy is empty after about 2 s (light), 2.6 s (medium)
# and 4.5 s (heavy), then falls. Wrong: it sinks while energy lasts, or never empties.
# expect[light]: first(agent0.energy <= 0 during start..end) in [1800, 2200]
# expect[medium]: first(agent0.energy <= 0 during start..end) in [2340, 2860]
# expect[heavy]: first(agent0.energy <= 0 during start..end) in [4050, 4950]
# expect: always agent0.z in [19.9m, 20.1m] during 100..1700
# expect: agent0.z@end < 19m
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
scene="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/$(basename "${BASH_SOURCE[0]}")"
if [[ -z "${SCENE_TRACE:-}" ]]; then
    cd "$(git rev-parse --show-toplevel)"
fi
trace="${SCENE_TRACE:-bazel-bin/tools/scene_viewer/scene_trace}"

for suit in light medium heavy; do
    args=(--map flat --suit "$suit" --spawn-xy 0,0,20000 --until 7000 --do "jet:7000@0")
    "$trace" --out /dev/null "${args[@]}" --expect "$scene" --expect-tag "$suit" --verify-determinism
done
