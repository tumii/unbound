#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# P-VIS-05 Teamless: a team-0 ego among team-0 agents at 5 m, 18 m and 40 m. Agents within 10/25 m show
# corners and bars, the one at 40 m (not looked at) nothing; the camera looks along +x, the 40 m agent
# off to the side.
# Wrong: every agent bare, or every agent marked.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/vis_b_teamless}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --map flat \
    --ego-team 0 \
    --hud default \
    --knowledge \
    --agent suit=light,team=0,x=5000 \
    --agent suit=medium,team=0,x=17000,y=6000 \
    --agent suit=light,team=0,x=28000,y=-28000 \
    --camera third \
    --size 1280x720 \
    --at 300
