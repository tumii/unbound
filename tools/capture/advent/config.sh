# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Sourced by the advent capture scripts; defines advent_config and runs nothing.
#
# advent_config DIR: writes the capture config directory DIR for the advent scripts.
#   Copies configs/default.*.cfg, configs/no.hud.cfg, configs/pov.hud.cfg and configs/video.hud.cfg;
#   writes player.<kind> (default.<kind> with self_view = high) and four HUD sets:
#   - killfeed.hud.cfg: video.hud.cfg without its score, announce, banner and match_strip elements
#     (event log only);
#   - ego.hud.cfg: pov.hud.cfg's player layout without ping, fps, debug_vectors, keymap, score,
#     announce, voice_menu and chat, and with no spectator element but the event log;
#   - spot.hud.cfg: as ego, but the player layout keeps chat (the spot callout) and the spectator
#     layout is pov.hud.cfg's;
#   - keys.hud.cfg: as ego, but the player layout keeps keymap (the followed agent's keys in a
#     replay) and drops the minimap.
#   Overwrites every file each call. Blanked elements keep their key ("hud_element_N = "), so each
#   set still has all 64 hud_element and 64 spectator_element lines.
#   Runs from the repo root.
advent_config() {
    local dir="$1"
    local file kind
    mkdir -p "$dir"
    cp configs/default.*.cfg configs/no.hud.cfg configs/pov.hud.cfg configs/video.hud.cfg "$dir/"
    for file in configs/default.*.cfg; do
        kind="${file#configs/default.}"
        sed 's/^self_view = .*/self_view = high/' "$file" > "$dir/player.$kind"
    done
    sed -E 's/^((hud|spectator)_element_[0-9]+ = )type=(score|announce|banner|match_strip) .*/\1/' \
        configs/video.hud.cfg > "$dir/killfeed.hud.cfg"
    sed -E -e 's/^(hud_element_[0-9]+ = )type=(ping|fps|debug_vectors|keymap|score|announce|voice_menu|chat) .*/\1/' \
        -e 's/^(spectator_element_[0-9]+ = )type=(panel|bar|weapons|chat|crosshair|minimap|score|compass|announce|banner|match_strip) .*/\1/' \
        configs/pov.hud.cfg > "$dir/ego.hud.cfg"
    sed -E -e 's/^(hud_element_[0-9]+ = )type=(ping|fps|debug_vectors|score|announce|voice_menu|chat|minimap) .*/\1/' \
        -e 's/^(spectator_element_[0-9]+ = )type=(panel|bar|weapons|chat|crosshair|minimap|score|compass|announce|banner|match_strip) .*/\1/' \
        configs/pov.hud.cfg > "$dir/keys.hud.cfg"
    sed -E 's/^(hud_element_[0-9]+ = )type=(ping|fps|debug_vectors|keymap|score|announce|voice_menu) .*/\1/' \
        configs/pov.hud.cfg > "$dir/spot.hud.cfg"
}
