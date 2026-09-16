#!/usr/bin/env bash
# PLAN-shock-payload-flag-drop: the shock-grenade counterpart to trace_d_kinetic_conc.sh -- same
# two-agent setup and timing (agent 1 light/team 2/`flag=1` at x=4000mm; the ego throws its arm's
# grenade, `impact:shock` instead of `impact:kinetic`, released at 600ms), so the direct hit lands
# on agent 1 at the same tick 76 (760ms): `event damage 0 1 250 projectile` (a full-energy (1000)
# light suit takes 25%, physics/shock.hpp's shockHitpoints) and `event flag dropped 1 1 0` fires,
# same as trace_d's. The `k_shock` payload's own drop contributes ZERO velocity to the flag
# (`k_in_place`, physics/flag_step.hpp's applyForcedFlagDrops), AND (PLAN-shock-payload-flag-drop
# fix round 1) the flag is now exempt from the push of the SAME grenade's own co-located
# detonation, since `applyFlagHits` skips exactly the explosion that force-dropped a flag
# `k_in_place` -- so "drop without extra impulse" holds for the whole tick, not just the
# assignment inside applyForcedFlagDrops. Measured against the actual trace: the flag's x is
# 4000mm just before the drop (tick 75) and 4064mm 50 ticks after it (tick 126, 1260ms) -- a 64mm
# move, comfortably inside the plan's own "stays within 500mm" bound (it in fact lands right back
# at agent 1's own feet and gets re-grabbed by them two ticks after landing, `event flag grabbed 1
# 1 2` at tick 78 -- agent 1 never moved and its arm reverted to a flag-handling item on release,
# so this is the ordinary grab rule doing exactly what it always does, not special-cased by this
# plan). Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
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
