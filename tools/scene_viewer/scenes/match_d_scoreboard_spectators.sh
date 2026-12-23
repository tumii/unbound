#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Shot D: the spectators group under the Tab scoreboard, every name 30 or 32 bytes long, at
# 1280x720 and 1920x1080: `few_closed` and `few_open` with 3 spectators under two teams of three,
# `many_open` with 40 spectators under two teams of 16. Arguments after the output directory go to
# every scene_viewer run (e.g. `--backend 2d`). Run `bazel build //tools/scene_viewer` first; this
# only runs the already-built binary (never builds it itself; run it outside the sandbox).
# ISSUE 26-12-22-47 At 1280x720 long kill lines run over the version stamp
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/match_d_scoreboard_spectators}"
shift || true

# teams <n>: fills `agents` with the --agent flags that make two teams of n beside the ego.
teams() {
    agents=()
    local i number
    for ((i = 1; i <= $1; i++)); do
        printf -v number '%03d' "$i"
        if ((i > 1)); then
            agents+=(--agent "team=1,x=$((i * 2000)),y=0,name=Core_Player_With_A_Long_Name_$number")
        fi
        agents+=(--agent "team=2,x=$((i * 2000)),y=4000,name=Deep_Player_With_A_Long_Name_$number")
    done
}

# shot <name> <players per team> <spectators>[,open] [scene_viewer flags...]
shot() {
    local name="$1" players="$2" spectators="$3" size
    shift 3
    teams "$players"
    for size in 1280x720 1920x1080; do
        bazel-bin/tools/scene_viewer/scene_viewer --out "$out/$name/${size#*x}" --size "$size" \
            --hud configs/default.hud.cfg --ego-team 1 --name Core_Player_With_A_Long_Name_001 \
            "${agents[@]}" --match --match-mode ctf --match-phase live \
            --scoreboard --scoreboard-spectators "$spectators" --at 0 "$@"
    done
}

shot few_closed 3 3 "$@"
shot few_open 3 3,open "$@"
shot many_open 16 40,open "$@"
