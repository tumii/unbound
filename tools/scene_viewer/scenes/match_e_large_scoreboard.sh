#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Shot E: the large scoreboard with its spectators group, every player name 32 bytes long, wide
# numbers in every column and a departed player per team, at 1280x720 and 1920x1080. `ctf_closed`,
# `ctf_open`, `tdm_closed` and `tdm_open`: two teams of five, 5 spectators, the group closed and
# open. `ctf_full`: two teams of 16, more rows than the board shows, so its scrollbar takes width.
# Arguments after the output directory go to every scene_viewer run (e.g. `--backend 2d`). Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary (never builds it
# itself; run it outside the sandbox).
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/match_e_large_scoreboard}"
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

# shot <name> <mode> <players per team> <spectators>[,open] [scene_viewer flags...]
shot() {
    local name="$1" mode="$2" players="$3" spectators="$4" size
    shift 4
    teams "$players"
    for size in 1280x720 1920x1080; do
        bazel-bin/tools/scene_viewer/scene_viewer --out "$out/$name/${size#*x}" --size "$size" \
            --hud configs/default.hud.cfg --ego-team 1 --name Core_Player_With_A_Long_Name_001 \
            "${agents[@]}" --match --match-mode "$mode" --match-phase live \
            --scoreboard --scoreboard-large --scoreboard-spectators "$spectators" --at 0 "$@"
    done
}

for mode in ctf tdm; do
    shot "${mode}_closed" "$mode" 5 5 "$@"
    shot "${mode}_open" "$mode" 5 5,open "$@"
done
shot ctf_full ctf 16 5 "$@"
