#!/usr/bin/env bash
# PLAN-shock-payload-flag-drop: the shock-grenade counterpart to trace_d_kinetic_conc.sh -- same
# two-agent setup and timing (agent 1 light/team 2/`flag=1` at x=4000mm; the ego throws its arm's
# grenade, `impact:shock` instead of `impact:kinetic`, released at 600ms), so the direct hit lands
# on agent 1 at the same tick 76 (760ms): `event damage 0 1 250 projectile` (a full-energy (1000)
# light suit takes 25%, physics/shock.hpp's shockHitpoints) and `event flag dropped 1 1 0` fires,
# same as trace_d's. The `k_shock` payload's own drop contributes ZERO velocity to the flag
# (`k_in_place`, physics/flag_step.hpp's applyForcedFlagDrops), and the SAME grenade's own
# co-located detonation never pushes it (PLAN-flag-as-projectile: the forced drop launches the
# flag projectile after every blast of the tick), so "drop without extra impulse" holds for the
# whole tick. The measured positions of the PLAN-shock-payload-flag-drop trace predate
# PLAN-flag-as-projectile and are not re-measured here. Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
#
# `--trace -` and `--verify-determinism` cannot share one invocation (parseSceneArgs rejects it --
# the two runs would otherwise interleave their trace text on stdout), so this script demonstrates
# both separately: first the trace to stdout, then a determinism check whose own exit code (0, or
# 4 naming the first diverging tick) becomes this script's own.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

args=(
    --agent "suit=light,team=2,x=4000,flag=1"
    --suit light --ego-team 1 --grenade impact:shock
    --do "0:aim_at:1@0,0:throw_hold:600@0"
    --until 1500
)

bazel-bin/tools/scene_viewer/scene_trace --out /dev/null "${args[@]}" --trace -
bazel-bin/tools/scene_viewer/scene_trace --out /dev/null "${args[@]}" --verify-determinism
