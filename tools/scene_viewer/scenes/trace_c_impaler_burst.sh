#!/usr/bin/env bash
# PLAN-impaler: a magazine-burst smoke scene built on trace_a_two_agents.sh's own two-agent
# pattern (scene_trace, not scene_viewer -- no GPU needed). Agent 0 (medium, team 1, impaler M in
# the medium slot) switches to it at tick 0 (scene_script's own input has no memory of a spawn's
# default slot, so every non-melee scene explicitly switches -- trace_b_shuriken_hit.sh's own
# precedent) and aims at agent 1 (light, team 2, standing still 12m out on +x) from tick 0, then
# holds fire from 50ms for 1500ms. The impaler M's magazine is 4 rounds at a 150ms
# burst interval and a 2000ms reload: shots fire at 50/200/350/500ms (ticks 5/20/35/50), all
# before tick 100, then rounds hit 0 and the reload starts the following tick (51), finishing
# around tick 251 -- so no 5th shot can fire before tick 250 (the 4th shot's tick, 50, plus 200),
# and fire_hold itself stops at tick 155 regardless. Expect exactly 4 `event fire` lines with
# tick < 100 and none with 100 <= tick < 250. Run `bazel build //tools/scene_viewer` first; this
# only runs the already-built binary.
#
# `--trace -` and `--verify-determinism` cannot share one invocation (parseSceneArgs rejects it --
# the two runs would otherwise interleave their trace text on stdout), so this script demonstrates
# both separately: first the trace to stdout, then a determinism check whose own exit code (0, or
# 4 naming the first diverging tick) becomes this script's own.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

args=(
    --agent "suit=light,team=2,x=12000"
    --suit medium --ego-team 1
    --weapons "melee,pistol,chaingun_s,impaler_m"
    --do "0:aim_at:1@0,0:switch:3@0,0:fire_hold:1500@50"
    --until 4000
)

bazel-bin/tools/scene_viewer/scene_trace --out /dev/null "${args[@]}" --trace -
bazel-bin/tools/scene_viewer/scene_trace --out /dev/null "${args[@]}" --verify-determinism
