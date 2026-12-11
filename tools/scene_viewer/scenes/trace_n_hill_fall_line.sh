#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Fall line on the skatepark's corner hill (scene_trace, `--map ubd_skatepark`, light then heavy):
# the suit stands on the hill's west flank just below the plateau, at (198 m, 283 m), holds ski only
# and looks west (down the face), then in a second run north (along the face). Correct, for both
# looks: it skis straight down the face to the foot, gaining speed, with no swing north or south
# and no clamp. Wrong: it swings sideways and hangs on the face, or slows on it.
# expect: never agent0.ski_locked == 1 during start..end
# expect: agent0.z@2000 < agent0.z@1000
# expect: agent0.z@4000 < agent0.z@3000
# expect: agent0.z@6000 < agent0.z@5000
# expect: min(agent0.z during start..end) < 80m
# expect: always agent0.y in [260m, 285m] during start..end
# expect: agent0.speed@6000 > 30m/s
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
scene="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/$(basename "${BASH_SOURCE[0]}")"
if [[ -z "${SCENE_TRACE:-}" ]]; then
    cd "$(git rev-parse --show-toplevel)"
fi
trace="${SCENE_TRACE:-bazel-bin/tools/scene_viewer/scene_trace}"

for suit in light heavy; do
    for look in 180 90; do
        args=(--map ubd_skatepark --suit "$suit" --spawn-xy 198000,283000 --until 8000
            --do "look:${look},0@0,ski:8000@0")
        "$trace" --out /dev/null "${args[@]}" --expect "$scene" --verify-determinism
    done
done
