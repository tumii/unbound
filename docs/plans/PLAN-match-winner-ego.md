# PLAN-match-winner-ego: the host can win a match, and an ffa match names its points leader

Status: ready
Pair: normal
Backlog source: docs/backlog/playtest-findings-11-25.md ("rabbit match is draw even though there is a point winner: screenshot_20261125_232829")
Concept sources: none (no `guidance/` row covers match verdicts).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A rabbit (ffa) match that ends on its time limit showed "MATCH OVER DRAW" although imot led the Score column with 283 against 263.
Two defects produce this:
- The winner was the listen host. The host is agent 0, and the summary verdict, the summary star and the k_match_end / k_map_end banners all read subject 0 as "nobody".
- The server picks a teamless match's winner by the damage-weighted stats formula (`matchTopScorer`), not by the banked tally that the ffa Score column shows. The banked tally includes flag-hold points.

This plan gives every match and map verdict an explicit "names a winner" marker, and makes the ffa winner the agent that leads the banked tally.

## Scope

- In:
  1. `MatchEventData::detail` of a k_match_end or k_map_end carries the new `k_verdict_detail_winner` (1) exactly when the event's `subject_agent` names the winner, agent 0 included. Every rules emission and the server's teamless rewrite set it.
  2. `MatchSummary::winner_agent` becomes `std::optional<std::uint64_t>`. The k_match_summary wire layout carries a presence byte.
  3. The teamless `k_kills` match end (score limit and time limit alike) names `bankedLeader(match)`: the unique top `agent_kills` holder with a positive tally. `killLimitWinner` is deleted.
  4. `matchBannerFor` (k_match_end, k_map_end) and `layoutMatchSummary` (verdict, player star) read the marker instead of `!= 0`.
- Out:
  - Sudden death for a tied top tally at the ffa score limit (ISSUE 26-11-03-20 stays open). After this plan such a tie ends the match as a draw (no winner) instead of naming the damage-weighted top scorer. That is closer to the decided rule and is all this plan does about it.
  - `k_round_end` and `k_round_start` subjects (0 still means "nobody" there; the round banner decides by `winner_team`, so they show correctly).
  - The HUD top score box ("0 : 0" in a teamless mode), the stats reset at go-live (`PLAN-go-live-reset`), and spot points.

## Current state (code at `250348b`)

- `unbound/game/match_event.hpp`: `MatchEventData{kind, round_index, subject_agent, other_agent, winner_team, detail, value, distance_mm}`. Per the doc block, a k_match_end's subject is "the match winner ... subject 0 and winner_team 0 = a draw". `detail` is unused (0) for k_match_end and k_map_end. The k_match_event wire codec (`net/messages.hpp` `encodeMatchEvent`) already carries `detail`, so marking it changes no event layout.
- `unbound/state/match_stats.hpp:215`: `std::uint64_t winner_agent = 0; ///< the k_match_end subject (0 = none)`.
- `src/unbound/rules/match.cpp`:
  - `endContinuousMatch(std::optional<std::uint8_t> winner_override, std::uint64_t subject)` (l. 591) pushes `k_match_end` with `subject`.
  - The teamless score-limit end calls it with `killLimitWinner(m).value_or(0)` (l. 928, under the `// ISSUE 26-11-03-20` comment).
  - The time-limit end goes through `applyOvertimeVerdict` -> `endContinuousMatch()` with subject 0. For `team_count < 2` `scoresTied` is false, so a teamless match always takes this path.
  - `sliceWarsHandleCapture` (l. 630, subject = the holder), `finishRound` (l. 670, `winner.value_or(0)` on a set win) and `endMap` (l. 713, `winner.value_or(0)`) are the other verdict emissions.
- `src/unbound/server/game_server.cpp:993-996`: for a continuous teamless k_match_end, `event.subject_agent = killLimitWinner(m_match).value_or(matchTopScorer())`. `matchTopScorer` (l. 1050) returns the unique top `scoreFor` over `m_match_stats.match.base`, or 0 when the top is shared or the table is empty. `buildMatchSummary` (l. 1071) copies `event.subject_agent` into `winner_agent`. For banked modes (teamless `k_kills`), each row's score is `m_match.agent_kills[id]`.
- `src/unbound/render/visuals.hpp:740-788` `matchBannerFor`: k_match_end is "MATCH DRAW" when `winner_team == 0 && subject_agent == 0` (code link `// ISSUE 26-11-03-23` at l. 741); "MATCH WON" needs `subject_is_viewer && subject_agent != 0`. k_map_end "MAP WON" needs `subject_agent != 0`.
- `src/unbound/ui/match_summary_layout.cpp`: l. 69 `player.winner = summary.winner_agent != 0 && ...`; l. 311-317 verdict `winner_agent != 0` -> "<name> WINS", else "DRAW".
- `src/unbound/net/messages.cpp:603/659` writes and reads `winner_agent` as a bare u64.
- Why the screenshot reads DRAW: rabbit is `game_mode = ffa`, `team_count = 0`, `score_limit = 300` (`configs/rabbit.server.cfg`). Both players stayed below 300, so the time limit ended the match. `matchTopScorer` gives imot `100*3 + 7971/100 = 379` against tumi's `300 + 67 = 367`, a unique winner. A subject that then reads as DRAW is agent 0, the host.
- `docs/status/modes.md` line 7 describes the old tie rule ("names the damage-weighted top scorer (ISSUE 26-11-03-20)"). ISSUE 26-11-03-23 (`docs/issues/low-26-11-03-23-agent-zero-as-nobody.md`) lists these banners and the summary.

## Design

### Rules

- New `k_verdict_detail_winner = 1` in `unbound/game/match_event.hpp`. The k_match_end and k_map_end rows of the doc block say: "detail = k_verdict_detail_winner when subject names the winner (any id, 0 included), else 0 and subject 0".
- New pure `bankedLeader` in `rules/match.hpp` replaces `killLimitWinner`, which is deleted (header, `.cpp`).
- `endContinuousMatch` loses its `subject` parameter. It computes `std::optional<std::uint64_t> const leader = bankedLeader(m)` itself. The function returns nullopt outside teamless `k_kills`, so every other continuous end is unchanged. It pushes `subject = leader.value_or(0)` and `detail = leader ? k_verdict_detail_winner : 0`. The score-limit call becomes `endContinuousMatch()`, and the `// ISSUE 26-11-03-20` comment stays on it.
- `sliceWarsHandleCapture`: detail `k_verdict_detail_winner` (the holder always names the winner). `finishRound` set win and `endMap`: detail `k_verdict_detail_winner` iff `winner` has a value.

### Server

- `GameServer::tick` l. 993: for a continuous k_match_end with `team_count == 0` and `scoring != k_kills`, set the subject and detail from `matchTopScorer()`. For teamless `k_kills`, keep the rules' event as it is.
- `matchTopScorer` returns `std::optional<std::uint64_t>` (nullopt for a shared top or an empty table).
- `buildMatchSummary`: `winner_agent = event.detail == k_verdict_detail_winner ? std::optional{event.subject_agent} : std::nullopt`.

### Wire

k_match_summary replaces `u64 winner_agent` with `u8 has_winner_agent` (0 or 1), then `u64 winner_agent` (0 when absent). Decode throws "net message: bad match summary" for a presence byte other than 0 or 1. There is no protocol version (STATUS "Current versions"), the snapshot is untouched, and the version stays 82.

### Presentation

`matchBannerFor` and `layoutMatchSummary` as in the sketch below. Remove the `// ISSUE 26-11-03-23` comment at `visuals.hpp:741`: the defect it marks is fixed there.

No new dependency edge: `render:visuals`, `ui:match_summary_layout`, `net:messages`, `server:game_server` and `rules:match` already depend on `//unbound/game:match_event` and `//unbound/state:match_stats` (check with `bazel query 'deps(<target>, 1)'` before adding a dep line; add none that already holds).

### Public API sketch

```cpp
// unbound/game/match_event.hpp
/// \brief `MatchEventData::detail` of a k_match_end or k_map_end whose `subject_agent` names the
///   winner. Any agent id is a valid winner, k_ego_agent_id (0) included. Every other k_match_end
///   or k_map_end carries detail 0 and subject 0 (a draw, a teamless match without a leader, an
///   abandoned or undecided map).
inline constexpr std::uint8_t k_verdict_detail_winner = 1;

// unbound/state/match_stats.hpp, MatchSummary
std::optional<std::uint64_t> winner_agent;  ///< the verdict's winner (any id, 0 included);
                                            ///< nullopt = no agent winner

// src/unbound/rules/match.hpp
/// \brief The teamless points leader: with team_count == 0 and ScoringKind::k_kills, the one
///   agent holding the highest agent_kills value when that value is > 0 and no other agent
///   holds it. nullopt in every other case: another team_count or scoring kind, an empty
///   agent_kills, a top value <= 0, or a top value shared by two or more agents. score_limit is
///   not read. Agent 0 (k_ego_agent_id) is a valid result. Pure.
[[nodiscard]] std::optional<std::uint64_t> bankedLeader(MatchState const& match);
```

`stepMatch`'s Doxygen (`rules/match.hpp`, the "Ending a continuous match ... also announces k_match_end" paragraph and the round, slice-wars and map-end bullets) is rewritten to say:
- Teamless k_kills, at the score limit and at the time limit alike: subject = `bankedLeader(next)`'s value and detail `k_verdict_detail_winner` when it has one; else subject 0 and detail 0. A tied top tally at the limit therefore ends the match without a winner.
- Every other continuous end: subject 0, detail 0.
- A round-based set win (`finishRound`) and a slice-wars capture: subject = the winner, detail `k_verdict_detail_winner`.
- k_map_end: subject = map_winner and detail `k_verdict_detail_winner` when there is a winner, else subject 0 and detail 0.

The sentence "k_ego_agent_id is 0 too, so a subject 0 alone does not tell the ego's win from no winner; killLimitWinner does" becomes "detail tells the ego's win (subject 0, detail k_verdict_detail_winner) from no winner (subject 0, detail 0)".

```cpp
// src/unbound/server/game_server.hpp, matchEvents() Doxygen, the teamless sentence becomes:
///   For a continuous match of a teamless mode (team_count 0) whose scoring is not k_kills,
///   tick() sets that k_match_end's subject to the top scorer of matchStats().match.base
///   (scoreFor with the mode's scoreWeightsFor, world/score_rules.hpp) and its detail to
///   k_verdict_detail_winner, or subject 0 and detail 0 when the top score is shared or the
///   table is empty; a teamless k_kills k_match_end keeps stepMatch's subject and detail
///   (bankedLeader); winner_team stays 0.
// matchSummaries() Doxygen: "winner_agent = the event's subject_agent when its detail is
//   k_verdict_detail_winner, else nullopt".

// src/unbound/render/visuals.hpp, matchBannerFor \detail for the two kinds becomes:
///   k_match_end with detail != k_verdict_detail_winner and winner_team 0 (a drawn or leaderless
///   match) shows "MATCH DRAW" in k_banner_neutral_color to every viewer. Any other k_match_end
///   shows "MATCH WON" to the viewer whose agent_id equals subject_agent when detail is
///   k_verdict_detail_winner (agent 0 included) or who is on winner_team, "MATCH LOST" to
///   another viewer on a numbered team, and "MATCH OVER" to the rest.
///   k_map_end shows "MAP WON" in k_banner_good_color to the viewer whose agent_id equals
///   subject_agent when detail is k_verdict_detail_winner (agent 0 included), and "MAP OVER" in
///   k_banner_neutral_color to everyone else.

// src/unbound/ui/match_summary_layout.hpp, layoutMatchSummary \detail, the two sentences become:
///   Player winner = winner_agent has a value && agent_id == *winner_agent (agent 0 included).
///   Verdict: winner_team != 0 -> "<teamDisplayName> WINS"; else winner_agent has a value ->
///   "<its row name, or ?> WINS"; else "DRAW".

// src/unbound/net/messages.hpp, encodeMatchSummary layout: "... i64 tick ns, u8
//   has_winner_agent (1 iff winner_agent has a value), u64 winner_agent (0 when absent), u8
//   winner_team ..."; decodeMatchSummary additionally throws "net message: bad match summary"
//   for a has_winner_agent byte other than 0 or 1.
```

### Blast radius

| Header | Target | rdeps (of 1645) |
|---|---|---|
| `unbound/game/match_event.hpp` | `//unbound/game:match_event` | 363 |
| `unbound/state/match_stats.hpp` | `//unbound/state:match_stats` | 317 |
| `net/messages.hpp` | `//src/unbound/net:messages` | 157 |
| `rules/match.hpp` | `//src/unbound/rules:match` | 106 |
| `render/visuals.hpp` | `//src/unbound/render:visuals` | 96 |
| `server/game_server.hpp` | `//src/unbound/server:game_server` | 94 |
| `ui/match_summary_layout.hpp` | `//src/unbound/ui:match_summary_layout` | 34 |

The draft can't be kept inside three modules: the "nobody" marker is read wherever a verdict is shown (game and state data, rules, server, net, render, ui). Every module's edit is a few lines, and the two shared data headers each get one small step of their own (steps 1 and 2).

Expected size: 11 production files, about 60 to 80 coder turns. The changes are mechanical once the marker exists.

### Derived data

- Snapshot version, kernel hash, replays: unchanged. `MatchState` is not serialized into snapshots by this plan, and `detail` was already on the event wire. Check `sync/serialization.cpp` for `agent_kills`/`match_winner`; neither is touched.
- k_match_summary wire layout: changed (in scope, no version byte exists).
- `docs/status/modes.md` line 7 tie sentence: changes (the orchestrator's writeback; the coder does not edit status).

## Acceptance criteria

1. `grep -rn killLimitWinner src unbound` finds nothing.
2. Every `MatchEventKind::k_match_end` and `k_map_end` construction in `src/unbound/rules/match.cpp` and the teamless rewrite in `game_server.cpp` set `detail` to `k_verdict_detail_winner` exactly when the subject names a winner (diff read).
3. A teamless `k_kills` match whose time limit runs out with agent 0 holding the unique highest positive tally produces a summary with `winner_agent == 0` (has a value) and a k_match_end with subject 0 and detail `k_verdict_detail_winner` (test).
4. `matchBannerFor` returns "MATCH WON" for the viewer that is the winner, agent 0 included, and "MATCH DRAW" only for a k_match_end without the marker and with winner_team 0 (test).
5. `layoutMatchSummary` with `winner_agent = 0` and a row of id 0 gives the verdict "<that row's name> WINS" and stars that row (test).
6. `decodeMatchSummary(encodeMatchSummary(s)) == s` for `winner_agent` nullopt, 0 and a non-zero id; a presence byte of 2 throws (test).
7. `visuals.hpp` no longer carries the `ISSUE 26-11-03-23` comment.
8. The merge gates in CLAUDE.md pass.

## Test contract

- `bankedLeader`:
  - Classes: teamless k_kills with a unique positive top (non-zero id; agent 0) -> that id.
  - A shared top -> nullopt.
  - Empty `agent_kills` -> nullopt.
  - Every tally <= 0 -> nullopt.
  - A unique top below `score_limit` -> still that id (score_limit not read); `score_limit` 0 -> still that id.
  - `team_count > 0` -> nullopt; scoring `k_lives`, `k_none` or `k_captures` -> nullopt.
  - Boundary: top value 1 against 0 -> the holder of 1.
- `stepMatch`, through its public input:
  - Teamless k_kills, time limit reached: unique leader (agent 0 and another id) -> one k_match_end with that subject and detail `k_verdict_detail_winner`; shared top -> subject 0, detail 0.
  - Teamless k_kills, score limit reached: unique leader -> subject and marker; two agents at the same top value >= the limit -> subject 0, detail 0 (the match still ends).
  - Team mode (tdm) time-limit end -> subject 0, detail 0, winner_team as before.
  - Duel set win -> subject the winner, detail marker.
  - Slice-wars capture -> subject the holder, detail marker.
  - k_map_end with a winner -> marker; with none -> subject 0, detail 0.
- `GameServer::tick`/`matchSummaries`:
  - Teamless k_kills end -> `winner_agent` equals the banked leader, also when the damage-weighted stats formula would pick someone else (give the stats-formula leader the lower tally).
  - Teamless non-k_kills (roam or teamless k_lives) end -> the stats top scorer, nullopt on a shared top.
  - Team mode -> `winner_agent` nullopt and winner_team set.
- `matchBannerFor`: the k_match_end and k_map_end rows of the sketch, per viewer class:
  - The subject with the marker, for viewer 0 and for a non-zero viewer.
  - Another numbered-team viewer.
  - A teamless viewer and a spectator.
  - Subject 0 without the marker for viewer 0 (DRAW, MAP OVER).
- `layoutMatchSummary`: `winner_agent` nullopt, 0 (row present), a non-zero id (row present), an id no row has ("? WINS"); a team winner takes precedence over `winner_agent`.
- Codec: the three round trips above; presence byte 2 throws; truncation inside the new byte throws "net message: truncated match summary".
- Smoke (`src/unbound/app/rabbit_preset_smoke_test.cc`, a new case beside the score-limit one):
  - Load the shipped `rabbit` preset and override `time_limit_s` to a few seconds.
  - Let the ego (agent 0) bank a higher tally than a second agent below `score_limit`, then tick past the limit.
  - The match summary goes through `encodeMatchSummary`/`decodeMatchSummary` and `layoutMatchSummary` and reads "<ego name> WINS".
  - `matchBannerFor(k_match_end, {0, 0})` is "MATCH WON".
- Existing tests that pin the old behaviour are rewritten to the new contract, not kept beside it:
  - `killLimitWinner` tests in `match_test.cc`.
  - The shared-top-tally-names-the-top-scorer case in `game_server_test.cc`.
  - `winner_agent != 0` assumptions in the layout tests.
- Do not test: score weights or the 100-per-kill constant, banner colours beyond the kind, exact tick counts of the time limit.

## Playtest steps

P-MOD-81:
- Host `./play --host` on `rabbit_hole` with the `rabbit` preset (`/force rabbit` or the server preset), with one joining client. Play until the time limit with the host holding the higher Score.
- Correct: the host sees "MATCH WON" and the summary reads "<host name> WINS" with the host's row starred. The client sees "MATCH OVER" and the same verdict.
- Wrong: "MATCH DRAW" / "DRAW" for either.
- Repeat with the client leading: the verdict names the client. The client sees "MATCH WON", the host "MATCH OVER".

## Sequencing

1. `unbound/game/match_event.hpp`: add `k_verdict_detail_winner` and rewrite the k_match_end/k_map_end doc rows. Nothing else; green on its own.
2. `unbound/state/match_stats.hpp` `winner_agent` -> optional. In the same step, fix every production user so the tree stays green:
   - `net/messages.{hpp,cpp}` presence byte.
   - `ui/match_summary_layout.{hpp,cpp}` l. 69 and l. 313. `optional != 0` compiles but is wrong, so change both by hand.
   - `server/game_server.cpp` `buildMatchSummary`, temporarily `winner_agent = event.subject_agent` when non-zero, until step 4.
   - Existing tests that assign or compare `winner_agent` keep compiling.
3. `rules/match.{hpp,cpp}`: `bankedLeader`, delete `killLimitWinner`, `endContinuousMatch` without `subject`, and the detail marker at the four verdict emissions. In the same step, replace the server's `killLimitWinner(m_match).value_or(matchTopScorer())` call with the step-4 rule so it compiles.
4. `server/game_server.{hpp,cpp}`: `matchTopScorer` -> optional, the teamless non-k_kills rewrite with the marker, `buildMatchSummary` from the marker, Doxygen.
5. `render/visuals.hpp` `matchBannerFor` and its Doxygen; remove the issue comment.

Steps 3 and 4 may be one commit. The plan touches `rules/match.cpp` and `server/game_server.cpp`, which `PLAN-go-live-reset` also edits: do not run the two side by side.

## For the orchestrator

- ISSUE 26-11-03-23: after this plan, only the `k_round_start`/`k_round_end` subjects still use 0 as "nobody", and their banners decide by `winner_team`. Rewrite the issue to that remainder, or close it if you judge the remainder harmless. Its code link at `visuals.hpp:741` goes away with step 5; if the issue stays open, it needs a new link (e.g. at `finishRound`'s k_round_end in `rules/match.cpp`).
- `docs/status/modes.md` line 7: "a shared top tally at the limit ends it too and names the damage-weighted top scorer" becomes "ends it as a draw (no winner)"; ISSUE 26-11-03-20 (sudden death) stays.
- P-MOD-81 assumes this plan lands before the other 11-25 plans; renumber if another P-MOD lands first.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (none is).
- [x] Every number has a source; the screenshot's 379 / 367 recomputed from `scoreWeightsFor(k_kills) = {100, 1, 0, 0}`.
- [x] Current-state claims cited from code at `250348b`.
- [x] No geometric premise; no probe needed. Derived data listed.
- [x] P-MOD-81 free; ISSUE 26-11-03-20 and 26-11-03-23 exist.
- [x] No new dependency edge.
- [x] Blast radius filled in; shared data headers are steps of their own; 11 files.
- [x] Simulation invariants untouched (`stepMatch` stays pure; no sim state).
- [x] Criteria and test contract cover every In line.
- [x] Open questions empty.
