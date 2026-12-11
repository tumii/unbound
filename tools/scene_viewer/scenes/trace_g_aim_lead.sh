#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Lead aim on a strafing target, judged from the outcome digest. Agent 0 (Alpha, medium, team 1,
# impaler M in slot 2) leads agent 1 (Bravo, medium, team 2) from tick 0 with `aim_lead:1` and
# holds fire from 500 ms for 6 s; Bravo stands 50 m out along +x, faces Alpha and strafes left for
# 6.5 s. Correct: the impaler bolts meet Bravo, Bravo dies, and the digest on stdout has a `kill`
# line (killer "Alpha", victim "Bravo", weapon impaler_m, cause projectile), a `hits source="Alpha"
# target="Bravo"` line and one `final` line per agent; with `:120` the bolts trail the strafer and
# miss: the lag trails a crossing target by design. Wrong: no damage event from 0 to 1 (what
# `aim_at:1` in place of `aim_lead:1` gives: the bolts trail the strafer).
# expect[lead]: count(death[killer=0,victim=1] during start..end) == 1
# expect[lag]: count(fire[owner=0] during start..end) >= 1
# expect[lag]: count(damage[source_owner=0,target_agent=1] during start..end) == 0
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
scene="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/$(basename "${BASH_SOURCE[0]}")"
if [[ -z "${SCENE_TRACE:-}" ]]; then
    cd "$(git rev-parse --show-toplevel)"
fi
trace="${SCENE_TRACE:-bazel-bin/tools/scene_viewer/scene_trace}"

args=(
    --map flat
    --suit medium --ego-team 1 --weapons "sword,pistol,impaler_m" --slot 2 --name Alpha
    --agent "suit=medium,team=2,x=50000,y=0,yaw=180,name=Bravo"
    --until 6500
)
"$trace" --out /dev/null "${args[@]}" --do "0:aim_lead:1@0,0:fire_hold:6000@500,1:move:l:6500@0" \
    --digest - --expect "$scene" --expect-tag lead --verify-determinism
"$trace" --out /dev/null "${args[@]}" --do "0:aim_lead:1:120@0,0:fire_hold:6000@500,1:move:l:6500@0" \
    --expect "$scene" --expect-tag lag --verify-determinism
