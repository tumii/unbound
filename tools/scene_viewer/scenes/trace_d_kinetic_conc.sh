#!/usr/bin/env bash
# PLAN-shock-payload-flag-drop: a kinetic-grenade direct-hit smoke scene built on
# trace_a_two_agents.sh's own two-agent pattern (scene_trace, not scene_viewer -- no GPU needed).
# Agent 1 (light, team 2, `flag=1` -- carries a freshly-seeded team-1 flag) stands still at
# x=4000mm; the ego (light, team 1, `--grenade impact:kinetic` -- the arm's own grenade, impact
# chassis so it detonates on its first contact) aims at agent 1 from tick 0 and charges/releases
# the arm's throw (`throw_hold:600` -- past the arm's k_arm_spinup_ns of 500ms, so releasing at
# 600ms launches immediately). The thrown grenade (41.6 m/s) covers the 4m gap and lands a direct
# hit on agent 1 at tick 76 (760ms): `event damage 0 1 1 projectile` lands (the direct-hit kinetic-
# energy formula, floored at 1) and `event flag dropped 1 1 0` fires (agent 1, flag team 1, no
# acting team) -- the kinetic payload's direct hit forces the carried flag out "conced" along the
# hit direction (`k_flag_conc_speed_mm_s`, physics/flag.hpp). The SAME tick's `event explosion`
# (every grenade explodes on an agent contact regardless of chassis) additionally nudges the newly
# `k_flying` flag via the pre-existing blast-proximity rule (`physics/flag_step.hpp`'s
# `applyFlagHits`, unrelated to this plan) -- kinetic gets NO exemption from that push (only a
# `k_in_place`/shock drop does, PLAN-shock-payload-flag-drop fix round 1), so both effects stack.
# Measured against the actual trace: the flag's x is 4000mm just before the drop (tick 75) and
# 8000mm 50 ticks after it (tick 126, 1260ms -- clamped by this scene's flat-floor play bounds,
# `k_flag_conc_speed_mm_s` alone would carry it well past that) -- a 4000mm move, easily clearing
# the plan's own ">1000mm within 50 ticks of the drop" bound. Run `bazel build
# //tools/scene_viewer` first; this only runs the already-built binary.
#
# `--trace -` and `--verify-determinism` cannot share one invocation (parseSceneArgs rejects it --
# the two runs would otherwise interleave their trace text on stdout), so this script demonstrates
# both separately: first the trace to stdout, then a determinism check whose own exit code (0, or
# 4 naming the first diverging tick) becomes this script's own.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

args=(
    --agent "suit=light,team=2,x=4000,flag=1"
    --suit light --ego-team 1 --grenade impact:kinetic
    --do "0:aim_at:1@0,0:throw_hold:600@0"
    --until 1500
)

bazel-bin/tools/scene_viewer/scene_trace --out /dev/null "${args[@]}" --trace -
bazel-bin/tools/scene_viewer/scene_trace --out /dev/null "${args[@]}" --verify-determinism
