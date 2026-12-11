#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Fall damage of a flat landing (scene_trace, not scene_viewer -- no GPU needed). Each suit falls
# from rest 60 m above the flat floor (`--spawn-xy 0,0,60000`, as after jetting straight up 60 m)
# and lands flat without ski. Correct: about a quarter of the armor gone at about 33 m/s, alive.
# Wrong: dead. Over-corrected: nothing lost.
# expect: (agent0.armor@start - agent0.armor@end) / agent0.armor@start in [20%, 30%]
# expect: max(agent0.speed during start..end) in [30m/s, 36m/s]
# expect: count(death during start..end) == 0
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
scene="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/$(basename "${BASH_SOURCE[0]}")"
if [[ -z "${SCENE_TRACE:-}" ]]; then
    cd "$(git rev-parse --show-toplevel)"
fi
trace="${SCENE_TRACE:-bazel-bin/tools/scene_viewer/scene_trace}"

for suit in light medium heavy; do
    args=(--map flat --suit "$suit" --spawn-xy 0,0,60000 --until 6000)
    "$trace" --out /dev/null "${args[@]}" --expect "$scene" --verify-determinism
done
