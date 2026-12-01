#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The checked-in two-agent scene every later smoke scene builds on. Agent 1 (medium, team 2) stands
# still at x=6000mm; agent 0 (light, team 1, chaingun S loaded in the small slot) aims at agent 1
# from tick 0, switches to the small slot, and holds fire from 50ms for 800ms -- a simple two-agent
# damage exchange proving the runner steps N agents deterministically, with no GPU needed
# (scene_trace, not scene_viewer). Run `bazel build //tools/scene_viewer` first; this only runs the
# already-built binary.
#
# `--trace -` and `--verify-determinism` cannot share one invocation (parseSceneArgs rejects it
# -- the two runs would otherwise interleave their trace text on stdout), so this script
# demonstrates both separately: first the trace to stdout, then a determinism check whose own
# exit code (0, or 4 naming the first diverging tick) becomes this script's own.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

args=(
    --map flat
    --agent "suit=medium,team=2,x=6000"
    --suit light --ego-team 1 --weapons "sword,pistol,chaingun_s"
    --do "0:aim_at:1@0,0:switch:2@0,0:fire_hold:800@50"
    --until 1500
)

bazel-bin/tools/scene_viewer/scene_trace --out /dev/null "${args[@]}" --trace -
bazel-bin/tools/scene_viewer/scene_trace --out /dev/null "${args[@]}" --verify-determinism
