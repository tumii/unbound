# The compact scoreboard cannot keep the local player's row

Area: ui, spawn funnel
Where: `src/unbound/ui/scoreboard_layout.hpp` `fitScoreboardBlocks`

On a crowded board a fitted block shows its top scorers and folds the rest into "+N more". `ScoreRow` does not identify the local player, so a low-ranked player cannot find their own row on a full server.

Done when the local player's row is always shown, or the limit is accepted.
