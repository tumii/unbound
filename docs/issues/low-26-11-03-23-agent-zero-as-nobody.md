# Agent id 0 doubles as "nobody" in subject fields

Area: render-3d, ui, rules, net
Where: `src/unbound/render/visuals.hpp` (the k_match_end and k_map_end banners read `subject_agent == 0` as a draw or no winner); `MatchSummary::winner_agent` and the summary card star; `rules/match.cpp` (`killLimitWinner(m).value_or(0)`, and the match events' `subject_agent`, which is still 0 for "no winner")

`k_ego_agent_id` is 0, the local player or host. Inside the rules the round, set and map winners are optional (`MatchState::match_winner`, `map_winner`, `MapVerdict::winner`), so the ego scores, wins sets and maps like any agent. The wire and display side still uses 0 for "no agent": the ego's duel summary card is not starred and its map win reads "MAP OVER". Flag events now carry an explicit origin, so only `FlagEventOrigin::k_timer` means no agent there; the other fields have no such marker.

Done when every "nobody" in a subject field has its own sentinel or flag, not 0.
