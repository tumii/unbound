# The Tab scoreboard can fold the local player's own row into "+N more"

Severity: low
Where: src/unbound/ui/scoreboard_layout.hpp `fitScoreboardBlocks`, src/unbound/render/hud_common.cpp `drawScoreboard`

The Tab scoreboard fits its rows to the screen: a block that does not fit shows its top present players by score and one "+N more" row.
`ScoreRow` does not mark the local player, so a player ranked near the bottom of a full team (16v16 at 720 logical px, or any screen once enough players have left) loses their own row.
Done when `ScoreRow` carries a local flag and `fitScoreboardBlocks` always keeps that row among the shown players, with the fit tests extended to it.
- [ ] The first column ("player", names) touches the team box's left border and "SCORE" touches the right one; glyphs merge with the box line.
