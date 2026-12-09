#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# A ctf flag run on katabatic_ta, written as a server replay: agent 0 follows the searched route
# routes/katabatic_ta.json (light, team 1) under real match rules, alone. It spawns 10 m above
# the route's spawn point, flies the route, grabs team 2's flag and carries it home. The replay
# follows agent 0; the window is 100 s, longer than the route's capture time.
#
# Correct: the digest (stdout) lists a `kind=grabbed` and then a `kind=captured` flag line, both
# by agent 0 (bot_light, agent_team=1, flag_team=2), at the grab and capture times route_replay
# prints for the same route file.
# Wrong: no grab or capture, the runner starting on the ground, standing still or circling a
# waypoint.
#
# Run `bazel build //tools/scene_replay:scene_replay` first; this only runs the already-built
# binary. The first argument overrides the output path.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-generated/scene_replay/demo_c_route_runner.replay.ubd}"

bazel-bin/tools/scene_replay/scene_replay --out "$out" \
    --map katabatic_ta --mode ctf --route-agent 0=routes/katabatic_ta.json --viewer 0 \
    --until 100000 --digest -

echo "./play --replay $out"
