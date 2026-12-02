#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# ISSUE 26-09-07-17 Deployable scenes: camera range and cosmetic fixtures
# The two deployable kinds rendered at once -- a protector turret (tower + dome + aimed barrel) and
# a mine (a flat disc), both placed near the agent, over the default HUD. A fixed back camera well
# clear of the agent (--distance 9000) so both offset props (+3000/-1500 and +2000/+1500 from the
# agent) are actually in frame, not just the agent's own capsule. Wrong: no barrel, a barrel that
# doesn't match the scripted aim_yaw/aim_pitch, a mine drawn as a box instead of a disc, the
# protector's tower sunk into the ground (its centre must sit at ground + its own half height, same
# as deployPlacement). Run `bazel build //tools/scene_viewer` first; this only runs the
# already-built binary (never builds it itself; run it outside the sandbox).
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/deployables}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --hud default \
    --suit heavy \
    --camera back \
    --distance 9000 \
    --size 1280x720 \
    --deployables \
    --at 300
