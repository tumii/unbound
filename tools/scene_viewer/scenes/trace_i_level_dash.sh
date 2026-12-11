#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Level dash from a standstill (scene_trace, flat map, each suit at full energy): the forward key
# is held on the dash tick only (500 ms); a second dash 200 ms later. Correct: the speed jumps at
# once to about 10.5 m/s light, 16 m/s medium, 32 m/s heavy; the dash leaves about 40 / 30 / 20 %
# of the energy; the second dash is refused (no energy spent). Wrong: a light gets two dashes.
# expect[light]: max(agent0.hspeed during 500..600) in [8.9m/s, 12.1m/s]
# expect[light]: agent0.energy@600 / agent0.energy@start in [35%, 45%]
# expect[medium]: max(agent0.hspeed during 500..600) in [13.6m/s, 18.4m/s]
# expect[medium]: agent0.energy@600 / agent0.energy@start in [25%, 35%]
# expect[heavy]: max(agent0.hspeed during 500..600) in [27.2m/s, 36.8m/s]
# expect[heavy]: agent0.energy@600 / agent0.energy@start in [15%, 25%]
# expect: agent0.energy@800 == agent0.energy@600
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
scene="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/$(basename "${BASH_SOURCE[0]}")"
if [[ -z "${SCENE_TRACE:-}" ]]; then
    cd "$(git rev-parse --show-toplevel)"
fi
trace="${SCENE_TRACE:-bazel-bin/tools/scene_viewer/scene_trace}"

for suit in light medium heavy; do
    args=(--map flat --suit "$suit" --until 1500 --do "move:f:10@500,dash@500,move:f:10@700,dash@700")
    "$trace" --out /dev/null "${args[@]}" --expect "$scene" --expect-tag "$suit" --verify-determinism
done
