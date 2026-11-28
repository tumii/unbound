# Agent id 0 doubles as "nobody" in round subject fields

Area: rules, net, render-3d
Where: `src/unbound/rules/match.cpp` (`finishRound`: `k_round_end` carries `winner.value_or(0)`; `k_round_start`); `unbound/game/match_event.hpp` (class-level `\detail`); `src/unbound/server/game_server_test.cc` (`ATeamlessMatchEndNamesTheTopScorer`, `ATeamlessTimeLimitEndNamesTheTopScorer`)

`k_ego_agent_id` is 0, the local player or host. `k_match_end` and `k_map_end` now mark a named winner with `k_verdict_detail_winner`, and `MatchSummary::winner_agent` is optional, so the ego wins matches and maps on screen. What remains:
- [ ] (a) `k_round_start` and `k_round_end` still use subject 0 for "no winner". Their banners decide by `winner_team`, so nothing reads wrong today; a future per-agent round banner would.
- [ ] (b) `match_event.hpp`'s class-level `\detail` still says "0 reads as none" with the host as a standing exception, without saying that `k_match_end` and `k_map_end` now resolve it through `detail`.
- [ ] (c) Two `game_server_test` names still state the old rule (the stats top scorer names a teamless `k_kills` winner); they pass because the killer is both banked leader and top scorer, and they do not assert `detail`.
Done when round subjects have their own marker or the remainder is accepted, and (b) and (c) say the current rule.
