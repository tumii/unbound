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
# agent overall, not per-agent). Agent 1 (light; run once on team 1 -- the SAME team as the
# ego/placer -- and once on team 2) starts at x=8000mm, closes to x=4443mm over the first ~700ms
# (`move:b:400@0`, coasting to a stop well inside the 4800mm capture radius -- 80% of the
# grenade's 6000mm blast radius -- but comfortably outside the ~600mm contact threshold), then
# holds still until it retreats (`move:f:2000@4000`).
#
# The mine is placed unarmed and arms about 3 s later -- inert (no detonation) despite the
# walker having been well inside the capture radius, and despite the ego's own earlier contact
# while placing it, the whole time it was unarmed. The walker's own retreat starts at 4000ms;
# the very first tick its distance rises past its held (alert) value, `event explosion` and
# `event deployable_destroyed` fire, whichever team the walker is on (no
# friend-or-foe). The blast lands on the walker too: mines are team-less (ISSUE 26-12-11-25).
# expect: first(deployable1.armed == 0 during start..end) < first(deployable1.armed == 1 during start..end)
# expect: first(explosion[weapon=mine] during start..end) > first(deployable1.armed == 1 during start..end)
# expect: first(explosion[weapon=mine] during start..end) in [4000ms, 4100ms]
# expect: count(deployable_destroyed[deployable_id=1] during start..end) == 1
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
#
# `--trace -` and `--verify-determinism` cannot share one invocation (parseSceneArgs rejects it --
# the two runs would otherwise interleave their trace text on stdout), so the expectation runs
# check determinism and the by-hand trace of the team-1 walker is printed separately.
set -euo pipefail
scene="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/$(basename "${BASH_SOURCE[0]}")"
if [[ -z "${SCENE_TRACE:-}" ]]; then
    cd "$(git rev-parse --show-toplevel)"
fi
trace="${SCENE_TRACE:-bazel-bin/tools/scene_viewer/scene_trace}"

scene_args() {
    args=(
        --map flat
        --agent "suit=light,team=$1,x=8000"
        --suit heavy --ego-team 1 --grenade ground_mine:explosive
        --do "0:throw_hold:600@0,0:move:b:2000@700,1:move:b:400@0,1:move:f:2000@4000"
        --until 4300
    )
}

for walker_team in 1 2; do
    scene_args "$walker_team"
    "$trace" --out /dev/null "${args[@]}" --expect "$scene" --verify-determinism
done

# The printed trace needs a reader; a test stops here.
if [[ -n "${SCENE_TRACE:-}" ]]; then
    exit 0
fi
scene_args 1
"$trace" --out /dev/null "${args[@]}" --trace -
