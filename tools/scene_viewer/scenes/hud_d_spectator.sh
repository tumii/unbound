#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# P-SPEC-03 The shipped spectator HUD and the player HUD of a followed player, in a match with a
# playback, eight players and one voice timer per team and side, at 1280x720 and 1920x1080:
# `names_*` the spectator layout with the longest weapon names, the current one with " (guided)";
# `spectator_*` the spectator layout with the followed player on team 1 and team 2, light and heavy,
# third person; `pov_*` the player layout as a first-person follow of a heavy on team 1 and team 2.
# Correct, spectator: status box above weapons box under the followed team's list and timers (left
# for team 1, right for team 2), the speed bar beside them towards the middle, timeline, buttons and
# speed dial at the bottom centre; each team's timers under its own list; the bottom corner
# opposite the stack empty (the viewer does not draw the chat window that stands there).
# Correct, pov: the player HUD, and left of the right speed bar the followed team's list with a
# short timeline, buttons and speed dial under it, above the weapons box; the O and D boxes under
# the score show the followed team's calls only.
# Correct in both: no text cut or overlapping, every weapon name readable at 1280x720.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/hud_d_spectator}"
V=bazel-bin/tools/scene_viewer/scene_viewer
mkdir -p "$out"
shot() {
    local name="$1" size="$2"
    shift 2
    "$V" \
        --out "$out/${name}_${size}" \
        --match --playback 60/300 --spectator-rows 8 \
        --voice-timer "offense1:tumi:back to front:12" \
        --voice-timer "defense1:mira:incoming:7" \
        --voice-timer "offense2:oskar:exit left:9" \
        --voice-timer "defense2:lena:incoming:4" \
        --size "$size" \
        "$@"
}
declare -A offense=([1]="tumi:back to front:12" [2]="oskar:exit left:9")
declare -A defense=([1]="mira:incoming:7" [2]="lena:incoming:4")
for size in 1280x720 1920x1080; do
    shot "names_team1_heavy" "$size" --spectator-hud --ego-team 1 --suit heavy --camera third \
        --weapons sword,revolver,shuriken_launcher_s,shuriken_launcher_m,grenade_launcher_l \
        --do "switch:4@0,laser:50@400" --at 800
    for team in 1 2; do
        for suit in light heavy; do
            shot "spectator_team${team}_$suit" "$size" --spectator-hud --ego-team "$team" \
                --suit "$suit" --camera third --at 100
        done
        shot "pov_team${team}_heavy" "$size" --hud configs/default.hud.cfg --pov-hud \
            --ego-team "$team" --suit heavy --camera first --at 100 \
            --voice-timer "offense:${offense[$team]}" --voice-timer "defense:${defense[$team]}"
    done
done
