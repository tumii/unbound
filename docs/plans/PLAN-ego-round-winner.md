# PLAN-ego-round-winner: the listen host's ego wins duel rounds, sets and maps

Status: ready
Pair: low
Backlog source: docs/backlog/playtest-findings-11-04.md ("duel: initial body does not work (warmup does not kill/get killed and HOST cannot get any points)"); developer, planning session: on the listen host the joiner's kills scored and the host's never did; on the dedicated server both scored.
Concept sources: guidance/unbound - gametypes.csv row "no-item maps (duel-mode),round-based gameplay, you have to do with what you spawn". No deviation file touches it.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

On a listen host the host's own player is agent 0 (`k_ego_agent_id`), and the round-based match rules read agent 0 as "nobody". So the host surviving a duel round is scored as a draw, and its set and map wins are dropped. This plan makes "no winner" explicit in the match state, so the host plays a duel like any joiner, which the default match (duel on drop, `--host`) depends on.

## Scope

- In: `rules` decides the round, set (match) and map winner of round-based modes with an explicit "no winner" (`std::optional`), so agent 0 wins rounds, scores, wins sets, counts toward the map and stays at the ladder's front after winning a set.
- Out: the wire and display side of issue 26-11-03-23 (the `k_match_end` and `k_map_end` banners in `render/visuals.hpp`, `MatchSummary::winner_agent` and the summary card star, `killLimitWinner(m).value_or(0)` for the teamless subject). The ego's duel cards are still not starred and its map win reads "MAP OVER". These stay in issue 26-11-03-23, which the orchestrator narrows.
- Out: the go-live respawn and the promoted duelist's Welcome (PLAN-go-live-respawn).

## Current state

- `unbound/state/match.hpp` `MatchState`: `std::uint64_t match_winner = 0` ("stays at the ladder's front when it rotates") and `std::uint64_t map_winner = 0`. Read and written only by `src/unbound/rules/match.cpp` and `match_test.cc` (grep over `src`, `tools`, `tests`).
- `src/unbound/rules/match.hpp` `MapVerdict { bool play_out; std::uint64_t winner = 0; }`, "0 = nobody: no candidates"; `mapVerdict` is used only in `match.cpp`.
- `src/unbound/rules/match.cpp`, all in the anonymous `MatchCall`:
  - `endRoundIfDecided` (line 485): `winner = survivors.size() == 1 ? survivors.front() : 0; winner_team = winner != 0 ? teamOf(m, winner) : 0;`. A lone surviving ego gets `winner_team` 0, which `finishRound` treats as a draw: no score, no set.
  - `finishRound(std::uint64_t winner, std::uint8_t winner_team)`: `m.match_winner = winner` on a set win; `recordMatchEnd(winner)`.
  - `recordMatchEnd` (line 526): `if (winner != 0) ++m.match_wins[winner];`.
  - `endMap(std::uint64_t winner)`: `map_winner = match_winner = winner`; the `k_map_end` event has `winner_team = teamOf(m, winner)`, which for "nobody" (0) is the ego's team whenever the ego is on a team.
  - `advanceMapClock`: `finishRound(0, 0)` for the decided-during-live map end.
  - The intermission (lines 782, 791-792): an abandoned match sets `match_winner = 0`; then `rotateQueue(m.match_winner)` (which keeps `id == winner` at the front, so "0 = nobody" keeps a duelling ego at the front) and `match_winner = 0`.
  - `setModeRules` (line 201) `m.match_winner = 0`; `resetMap` (line 580) `m.map_winner = 0`; `sliceWarsHandleCapture(holder)` `m.match_winner = holder`.
  - `mapVerdict`: `return MapVerdict{}` without candidates; `MapVerdict{true, 0}` for a play-out.
- `GameServer` ids start at 1 (`m_next_agent_id = 1`, `server/game_server.hpp`), so a dedicated server has no agent 0. That is why only the listen host showed the bug.
- Issue 26-11-03-23 (`docs/issues/low-26-11-03-23-agent-zero-as-nobody.md`) names this class of bug; it stays open for the wire and render part (Scope).

## Design

Module `rules` plus the data header `unbound/state/match.hpp`; no new dependency edge, no wire, snapshot or kernel change (`MatchState` is never serialized; `MatchStateData` does not carry the winners).

- `MatchState::match_winner` and `MatchState::map_winner` become `std::optional<std::uint64_t>` (default `std::nullopt`); `#include <optional>`.
- `MapVerdict::winner` becomes `std::optional<std::uint64_t>`: nullopt for a play-out and when there are no candidates.
- `match.cpp`:
  - `endRoundIfDecided`: `winner` = the lone survivor when exactly one duelist is not eliminated, else nullopt; `winner_team = winner ? teamOf(m, *winner) : 0`.
  - `finishRound(std::optional<std::uint64_t> winner, std::uint8_t winner_team)`. The `k_round_end` and `k_match_end` events keep their wire form, with `subject_agent = winner.value_or(0)` (the wire's 0 stays ambiguous; Scope). `match_winner = winner` on a set win; `recordMatchEnd(winner)`.
  - `recordMatchEnd(std::optional<std::uint64_t>)`: `++match_wins[*winner]` when engaged, agent 0 included.
  - `endMap(std::optional<std::uint64_t>)`: `map_winner = match_winner = winner`; the `k_map_end` event has `subject_agent = winner.value_or(0)`, `winner_team = winner ? teamOf(m, *winner) : 0`, `value` = its match wins (0 without winner).
  - `advanceMapClock`: `finishRound(std::nullopt, 0)`.
  - Intermission: the abandoned match resets `match_winner` (nullopt); `rotateQueue(std::optional<std::uint64_t> winner)` moves every duelist except `*winner` to the back (every duelist when nullopt); then `match_winner.reset()`.
  - `setModeRules` resets `match_winner`; `resetMap` resets `map_winner`.
- `match.hpp` Doxygen: `stepMatch`'s detail sentences that say "winner 0" for "no winner" (the round end "none or several is a draw (winner 0, no score)", "an abandoned match's winner 0 rotates every duelist", "subject map_winner") are restated with "no winner (nullopt; the event's subject 0)". `mapVerdict`'s "No candidates -> winner 0" becomes "-> no winner (nullopt)".

### Public API sketch

```cpp
// unbound/state/match.hpp, inside MatchState
/// The agent that won the match the current intermission ends, kept at the ladder's front when
/// it rotates; nullopt when nobody won (a draw, an abandoned match, no match decided yet).
/// Agent 0 (k_ego_agent_id) is a valid winner.
std::optional<std::uint64_t> match_winner;
/// The agent that won the map just ended; nullopt when nobody did. Agent 0 is a valid winner.
std::optional<std::uint64_t> map_winner;

// src/unbound/rules/match.hpp
/// \brief The verdict on a map: decided with a winner, or play the current set out.
struct MapVerdict {
    bool play_out = false;                ///< the tied leaders are all current duelists
    std::optional<std::uint64_t> winner;  ///< nullopt for a play-out and when there are no
                                          ///< candidates; agent 0 is a valid winner
};

/// \brief Who wins the map now.
/// \detail Candidates: every agent in `match_wins` plus every ladder entrant (0 wins when
///   absent). Leaders: the candidates with the most wins. One leader -> it wins. Several, all
///   among the first team_count ladder entries (the current duelists) -> play_out, no winner.
///   Otherwise the leader with the lowest ladder index wins; leaders not on the ladder rank after
///   every entrant, lower agent id first. No candidates -> no winner. Agent 0 is an agent like any
///   other. Pure.
[[nodiscard]] MapVerdict mapVerdict(MatchState const& match);
```

`stepMatch`'s contract changes only in what "a winner" is: every round-based rule that names a winner (round end, set end, map end, ladder rotation, `match_wins`) treats agent 0 as an agent. Its Doxygen states it in the bullets listed under Design.

### Blast radius

- `//unbound/state:match` (`unbound/state/match.hpp`): 70 dependents. `//src/unbound/rules:match` (`match.hpp`): 69, nearly the same set. Both headers change in one step (one rebuild of about 70 targets). No other header changes.
- Size: 4 files (`unbound/state/match.hpp`, `src/unbound/rules/match.hpp`, `src/unbound/rules/match.cpp`, and the existing `src/unbound/rules/match_test.cc` asserts that follow the type change), 2 packages of one subtree's data and rules, about 30 coder turns.

### Derived data

None. `MatchState` is not serialized (not in snapshots, replays or `MatchStateData`); no kernel hash, snapshot version, layout or map change.

## Acceptance criteria

- `MatchState::match_winner`, `MatchState::map_winner` and `MapVerdict::winner` are `std::optional<std::uint64_t>`; no line in `src/unbound/rules/match.cpp` compares an agent id with 0 to mean "no winner" (`grep -n "winner != 0\|winner == 0" src/unbound/rules/match.cpp` lists only `winner_team` comparisons).
- In a round-based mode, when agent 0 is the only duelist not eliminated, the round end has `winner_team` = agent 0's team and that team's score rises by 1, exactly as for any other agent id.
- When that score reaches `score_limit`, the set ends with `match_winner == 0` (engaged), and the next warmup's ladder keeps agent 0 at the front while the other duelist moves to the back.
- With `match_limit > 0`, agent 0's set wins count in `match_wins[0]`, and `mapVerdict` can name agent 0 as the map winner.
- An abandoned match (too few entrants in intermission) still rotates every duelist, agent 0 included, and leaves `match_winner` nullopt.
- A map end without a winner emits `k_map_end` with `winner_team` 0.
- The existing asserts in `match_test.cc` that read 0 as "no winner" (in `SetModeRulesClearsProgressButKeepsTeamsLadderAndParity`, `AFinishedMatchReturnsToWarmupWithTheLadderRotated`, `AnIntermissionWithTooFewEntrantsAbandonsTheMatchIntoWarmup`, `TheIntermissionAfterAMapEndResetsTheMap`, `NoCandidatesHasNoWinner`) assert nullopt instead; `bazel test //src/unbound/rules/...` passes.

## Test contract

For `stepMatch` (tests build a `MatchState` with duel rules, agent 0 and agent 1 on the ladder as the two duelists, and step it with `DeathEvent`s, as the existing `StepMatchTest`s do):
- Round end, survivor classes: the lone survivor is agent 0; is a non-zero agent; nobody survives (both eliminated in one step); time limit with two survivors. Assert the `k_round_end` `winner_team` and the team score. Agent 0's case must equal the non-zero case.
- Set end: the survivor reaches `score_limit` (boundary: score one below the limit does not end the set, at the limit it does). Assert `match_over`, `match_winner` engaged with the survivor's id, `k_match_end` `winner_team`.
- Rotation: after agent 0 wins a set, the intermission's warmup leaves agent 0 first in `queue` and agent 1 behind every other entrant. After an abandoned match (fewer entrants than `team_count` in intermission), every duelist rotates and `match_winner` is nullopt.
- Map level (`match_limit > 0`): agent 0's set win raises `match_wins[0]`; a map won by agent 0 sets `map_winner == 0` (engaged) and emits `k_map_end` with its team; a decided map clock with no candidates gives `map_winner` nullopt and `k_map_end.winner_team == 0`.

For `mapVerdict`: one leader is agent 0 -> winner 0 (engaged); no candidates -> nullopt; tied current duelists -> `play_out` and nullopt.

Smoke: through `GameServer` (the entry the hosts use), a duel with the ego (agent 0) and one other ladder entrant, both with bodies, live: the other duelist dies (any death path the existing server match smoke uses) -> the next `matchEvents()` holds `k_round_end` with the ego's team, and `matchStateData().team_scores` shows the point.

Do not test: the event `subject_agent` for "no winner" (still 0, owned by issue 26-11-03-23), banner text, summary rows.

## Playtest steps

P-MOD-55 Listen-host duel scoring (`./play --host` on one machine, `./play --connect <ip>` on another, `game_mode = duel`, `score_limit = 2`, `match_limit = 2`, `warmup_s = 5`): both `/ready`, kill the joiner as the host: "ROUND WON" for the host, the score box shows the host's point. Win the second round as host: the set ends for the host and the next warmup keeps the host as duelist. Repeat with the joiner winning. Wrong: "ROUND DRAW" or no point when the host survives; the host moved off the ladder after winning a set. Known and expected: the host's summary card is not starred and its map win reads "MAP OVER" (issue 26-11-03-23).

## Sequencing

1. `unbound/state/match.hpp`, `src/unbound/rules/match.hpp` and `match.cpp` together (the type change does not build without the rules), plus the `match_test.cc` asserts that follow the type (one commit; builds and `bazel test //src/unbound/rules/...` passes).
2. Doxygen in `match.hpp` restated as in Design (own commit).

Disjoint from PLAN-go-live-respawn, PLAN-rebuild-restarts-recording, PLAN-unique-round-ids and PLAN-settled-mine-linger. It can run in parallel with each, but its step 1 rebuilds the about 70 dependents of `state:match`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result; derived data is listed. (none apply)
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
