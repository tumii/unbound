# Match summary screen follow-ups

Area: ui, shell, app
Where: `src/unbound/ui/match_summary_layout.hpp`, `src/unbound/app/match_summary_screen.cpp`, `src/unbound/shell/frame_assembly.cpp`

- (a) The player's own HUD (health, ammo, crosshair, weapon keys) stays up during a highlight when the local player has a body; the death kill-cam switches to the spectator HUD instead. Decided: a highlight switches to the spectator HUD as the kill-cam does.
- (b) Highlights from a full replay file (local play, `--replay` playback); today only the live buffer.
- (c) Picture-in-picture highlight player (render-to-texture, a second replay world thread).
- (d) Grab cam: route fast-forward, then the grab in slow motion.
- (e) Per-set duel history on the map summary (needs a summary field) and team total rows on the tables.
- (f) Layout risks to confirm in playtest: CTF headers such as "Carrier assists" may clip at about 85 px per column, now with eleven columns (Score is last in every mode); a six-entry accuracy line may clip in the player column.

Done when each item is built, fixed or consciously dropped.
