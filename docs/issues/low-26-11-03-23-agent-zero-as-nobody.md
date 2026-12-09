# Agent id 0 doubles as "nobody" in round subject fields

Area: rules, net, render-3d
Where: `src/unbound/rules/match.cpp` (`finishRound`: `k_round_end` carries `winner.value_or(0)`; `k_round_start`)

`k_ego_agent_id` is 0, the local player or host. `k_match_end` and `k_map_end` now mark a named winner with `k_verdict_detail_winner`, and `MatchSummary::winner_agent` is optional, so the ego wins matches and maps on screen. What remains:
- [ ] (a) `k_round_start` and `k_round_end` still use subject 0 for "no winner". Their banners decide by `winner_team`, so nothing reads wrong today; a future per-agent round banner would. Decided: `k_round_end` carries the winner-detail marker as `k_match_end` does, with a test.
Done when round subjects have their own marker or the remainder is accepted.
