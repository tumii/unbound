#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# A direct-hit smoke scene built on trace_a_two_agents.sh's own two-agent pattern (scene_trace, not
# scene_viewer -- no GPU needed). Agent 0 (heavy, team 1, shuriken launcher L in the large slot)
# aims at agent 1 (light, team 2, standing still 15m out on +x) from tick 0, switches to the large
# slot, and fires once at 50ms -- at the shuriken's 138'888.89 mm/s launch speed the shot covers 15m
# in ~108ms, arriving well inside the 1500ms window and the round's own 5s lifetime. Expect exactly
# one `event damage 0 1 <n>` with `n` close to the contact rule plus the L row's hit_yield at muzzle speed
# (`nominalDirectHitDemand`, game/direct_hit.hpp) and NO `event explosion` line at all (the shuriken has no
# splash -- `yieldPropertiesForProjectile(k_shuriken).has_explosion` is false). Run `bazel build
# //tools/scene_viewer` first; this only runs the already-built binary.
#
# `--trace -` and `--verify-determinism` cannot share one invocation (parseSceneArgs rejects it --
# the two runs would otherwise interleave their trace text on stdout), so this script demonstrates
# both separately: first the trace to stdout, then a determinism check whose own exit code (0, or
# 4 naming the first diverging tick) becomes this script's own.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

args=(
    --map flat
    --agent "suit=light,team=2,x=15000"
    --suit heavy --ego-team 1
    --weapons "sword,pistol,chaingun_s,disc_launcher_m,shuriken_launcher_l"
    --do "0:aim_at:1@0,0:switch:4@0,0:fire@50"
    --until 1500
)

bazel-bin/tools/scene_viewer/scene_trace --out /dev/null "${args[@]}" --trace -
bazel-bin/tools/scene_viewer/scene_trace --out /dev/null "${args[@]}" --verify-determinism
