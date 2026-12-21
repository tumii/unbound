# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Sourced by the advent capture scripts; defines advent_config (and the sed expression it and
# 18/scenes.sh voice_hud share) and runs nothing.
#
# advent_config DIR: writes the capture config directory DIR for the advent scripts.
#   Copies configs/default.*.cfg, configs/no.hud.cfg and configs/video.hud.cfg; writes
#   player.<kind> (default.<kind> with self_view = high) and four HUD sets:
#   - killfeed.hud.cfg: video.hud.cfg without its score, announce, banner and match_strip elements
#     (event log only);
#   - ego.hud.cfg: default.hud.cfg's player layout without ping, fps, debug_vectors, keymap,
#     score, announce, voice_menu, voice_timers, queue and chat, and with no spectator element but
#     the event log;
#   - spot.hud.cfg: as ego, but the player layout keeps chat (the spot callout);
#   - keys.hud.cfg: as ego, but the player layout keeps keymap (the followed agent's keys in a
#     replay) and drops the minimap.
#   Overwrites every file each call. Blanked elements keep their key ("hud_element_N = "), so each
#   set still has all 64 hud_element and 64 spectator_element lines.
#   Runs from the repo root.

# The sed -E expression that blanks every spectator element but the event log, keeping its key.
advent_spectator_eventlog_only='/^spectator_element_[0-9]+ = type=eventlog /!s/^(spectator_element_[0-9]+ = ).+/\1/'

advent_config() {
    local dir="$1"
    local file kind
    mkdir -p "$dir"
    cp configs/default.*.cfg configs/no.hud.cfg configs/video.hud.cfg "$dir/"
    for file in configs/default.*.cfg; do
        kind="${file#configs/default.}"
        sed 's/^self_view = .*/self_view = high/' "$file" > "$dir/player.$kind"
    done
    sed -E 's/^((hud|spectator)_element_[0-9]+ = )type=(score|announce|banner|match_strip) .*/\1/' \
        configs/video.hud.cfg > "$dir/killfeed.hud.cfg"
    sed -E -e 's/^(hud_element_[0-9]+ = )type=(ping|fps|debug_vectors|keymap|score|announce|voice_menu|voice_timers|queue|chat) .*/\1/' \
        -e "$advent_spectator_eventlog_only" \
        configs/default.hud.cfg > "$dir/ego.hud.cfg"
    sed -E -e 's/^(hud_element_[0-9]+ = )type=(ping|fps|debug_vectors|score|announce|voice_menu|voice_timers|queue|chat|minimap) .*/\1/' \
        -e "$advent_spectator_eventlog_only" \
        configs/default.hud.cfg > "$dir/keys.hud.cfg"
    sed -E -e 's/^(hud_element_[0-9]+ = )type=(ping|fps|debug_vectors|keymap|score|announce|voice_menu|voice_timers|queue) .*/\1/' \
        -e "$advent_spectator_eventlog_only" \
        configs/default.hud.cfg > "$dir/spot.hud.cfg"
}
