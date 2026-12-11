#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Hover brake from a run (scene_trace, flat map, each suit): run forward (+x) for 1 s, jump at
# 1000 ms and from then hold jet alone, no direction. Correct: no jolt (most of the run speed is
# still there 100 ms later), the suit slows smoothly to a stop within two seconds, never swings
# back, and does not sink while its energy lasts. Wrong: a dead stop at once, drifting on, a sink.
# Over-corrected: an overshoot that swings back.
# expect: agent0.hspeed@1100 > 0.5 * agent0.hspeed@1000
# expect: first(agent0.hspeed < 0.5m/s during 1100..end) in [1500, 3000]
# expect: never agent0.vx < -100mm/s during 1000..end
# expect: always agent0.vz > -0.2m/s during 2400..2700
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
scene="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/$(basename "${BASH_SOURCE[0]}")"
if [[ -z "${SCENE_TRACE:-}" ]]; then
    cd "$(git rev-parse --show-toplevel)"
fi
trace="${SCENE_TRACE:-bazel-bin/tools/scene_viewer/scene_trace}"

for suit in light medium heavy; do
    args=(--map flat --suit "$suit" --until 6000 --do "move:f:1000@0,jump@1000,jet:5000@1000")
    "$trace" --out /dev/null "${args[@]}" --expect "$scene" --verify-determinism
done
