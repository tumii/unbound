# Match summary screen follow-ups

Area: ui, shell, app
Where: `src/unbound/ui/match_summary_layout.hpp`, `src/unbound/app/match_summary_screen.cpp`, `src/unbound/shell/frame_assembly.cpp`

- (b) Highlights from a full replay file (local play, `--replay` playback); today only the live buffer.
- (c) Picture-in-picture highlight player (render-to-texture, a second replay world thread).
- (d) Grab cam: route fast-forward, then the grab in slow motion.
- (e) Per-set duel history on the map summary (needs a summary field) and team total rows on the tables.
- (f) Layout risk to confirm in playtest: a six-entry accuracy line may clip in the player column.

Done when each item is built, fixed or consciously dropped.
