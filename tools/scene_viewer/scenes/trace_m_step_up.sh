#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Step-up (scene_trace, flat map, each suit): four agents run +x in parallel lanes at a box whose
# near face is at x = 2.5 m; box tops 0.10 m (agent0), 0.15 m (agent1), 0.30 m (agent2), 0.50 m
# (agent3). Correct: onto the two low boxes without a hop and without losing speed; the two high
# boxes stop the runner like a wall, with no lift. Wrong: a hop or a stop at a low box; thrown up
# or through a high one.
# expect: max(agent0.z during 300..600) in [90mm, 120mm]
# expect: max(agent1.z during 300..600) in [140mm, 170mm]
# expect: min(agent0.hspeed during 400..1000) >= 0.95 * max(agent0.hspeed during 300..390)
# expect: min(agent1.hspeed during 400..1000) >= 0.95 * max(agent1.hspeed during 300..390)
# expect: max(agent2.x during start..end) < 2500mm
# expect: max(agent3.x during start..end) < 2500mm
# expect: max(agent2.z during start..end) < 20mm
# expect: max(agent3.z during start..end) < 20mm
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
scene="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/$(basename "${BASH_SOURCE[0]}")"
if [[ -z "${SCENE_TRACE:-}" ]]; then
    cd "$(git rev-parse --show-toplevel)"
fi
trace="${SCENE_TRACE:-bazel-bin/tools/scene_viewer/scene_trace}"

for suit in light medium heavy; do
    args=(--map flat --suit "$suit" --until 4000
        --structure box:3000,0,50,500,1500,50 --structure box:3000,6000,75,500,1500,75
        --structure box:3000,12000,150,500,1500,150 --structure box:3000,18000,250,500,1500,250
        --agent "x=0,y=6000,suit=$suit" --agent "x=0,y=12000,suit=$suit" --agent "x=0,y=18000,suit=$suit"
        --do "move:f:4000@0,1:move:f:4000@0,2:move:f:4000@0,3:move:f:4000@0")
    "$trace" --out /dev/null "${args[@]}" --expect "$scene" --verify-determinism
done
