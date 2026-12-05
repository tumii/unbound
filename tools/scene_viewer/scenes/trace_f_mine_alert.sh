#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# A ground mine's timed arming, no-friend-or-foe alert and retreat-after-alert detonation
# (scene_trace, not scene_viewer -- no GPU needed). Agent 0 (the ego, heavy, team 1) throws its
# arm's ground_mine at tick 0 (`--grenade ground_mine:explosive`, `throw_hold:600` -- past the arm's
# own spinup); the arm places it 2000mm ahead along the ego's default facing (deployPlacement's own
# reach clamp, `k_deploy_reach_max_mm`), so the mine settles at x=2000mm. The ego then backs far
# away (`move:b:2000@700`, ending at x=-8000mm) so it is never again the mine's own nearest agent --
# otherwise a stationary ego closer than the walker would be what the mine tracks, and the walker's
# own retreat would never register as a distance RISE (the mine's own `d` is the single nearest
# agent overall, not per-agent). Agent 1 (light, team 1 -- the SAME team as the ego/placer) starts
# at x=8000mm, closes to x=4443mm over the first ~700ms (`move:b:400@0`, coasting to a stop well
# inside the 4800mm capture radius -- 80% of the grenade's 6000mm blast radius -- but comfortably
# outside the ~600mm contact threshold), then holds still until it retreats (`move:f:2000@4000`).
#
# Measured against the actual trace: the mine is placed at tick 66 (660ms) and its own
# `mine_armed` column is 0 through tick 365, flipping to 1 at tick 366 (3660ms, exactly
# k_mine_arm_delay_ns/10ms = 300 ticks after placement) -- inert (no detonation) despite the
# walker having been well inside the capture radius, and despite the ego's own earlier contact
# while placing it, the whole time it was unarmed. The walker's own retreat starts at tick 400;
# the very first tick its distance rises past its held (alert) value -- tick 401 (4010ms) --
# `event explosion` and `event deployable_destroyed` fire, even though the walker is the placer's
# own teammate (no friend-or-foe) and `friendly_fire` defaults off (no `event damage` lands on
# it -- the mine's own trigger rule and the separate friendly-fire damage gate are independent).
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
#
# `--trace -` and `--verify-determinism` cannot share one invocation (parseSceneArgs rejects it --
# the two runs would otherwise interleave their trace text on stdout), so this script demonstrates
# both separately: first the trace to stdout, then a determinism check whose own exit code (0, or
# 4 naming the first diverging tick) becomes this script's own.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

args=(
    --map flat
    --agent "suit=light,team=1,x=8000"
    --suit heavy --ego-team 1 --grenade ground_mine:explosive
    --do "0:throw_hold:600@0,0:move:b:2000@700,1:move:b:400@0,1:move:f:2000@4000"
    --until 4300
)

bazel-bin/tools/scene_viewer/scene_trace --out /dev/null "${args[@]}" --trace -
bazel-bin/tools/scene_viewer/scene_trace --out /dev/null "${args[@]}" --verify-determinism
