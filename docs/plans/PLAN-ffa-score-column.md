# PLAN-ffa-score-column: the scoreboard's SCORE shows the ffa points that end the match

Status: ready
Pair: low
Backlog source: docs/backlog/MINOR1-enable-rabbit.md (part 4 of 4)
Concept sources: guidance/unbound - gametypes.csv row "tdm / general" (the flag score this makes visible). No `guidance/deviation-*.md` or `under-playtest-*.md` touches the scoreboard.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Needs PLAN-flag-score-rules landed (`MatchState::agent_kills` then holds points, not only kills).

## Goal

With a flag kill multiplier and a hold score, an ffa player's points differ from its kills, and today no client can see them: the scoreboard's SCORE is a stats formula (100 per kill plus damage) and the limit is checked against a tally that never leaves the server.
This plan makes SCORE in ffa the very tally the score limit reads, so everyone sees who is close to winning a rabbit match.

## Scope

- In: one server function, `GameServer::scoreboardScore`, that both score producers (hosted and local play) call.
- In: in teamless kill scoring (ffa) SCORE is the agent's banked points; in every other mode SCORE stays `scoreFor` as today.
- Out: a new column, a wire change (SCORE already travels in `ScoreEntryData::score`), the top-centre match strip (in ffa it shows the sum of all points, `team_scores[0]`; see follow-ups), the match-end winner rule (`matchTopScorer` keeps reading `scoreFor`).
- Follow-up for the developer: the ffa match strip could show the leader's points against the limit; that is HUD work and wants its own draft.

Changed from what was discussed: the developer chose "per-agent points on the wire and a POINTS column". Reading the code showed the scoreboard already has a host-computed SCORE column on the wire, so the same result needs no wire change and no new column. The visible cost: in plain ffa (multipliers 1 : 1) SCORE now reads the kill count instead of 100 per kill plus a damage share.

## Current state

- `src/unbound/world/score_rules.hpp`: `scoreWeightsFor(scoring)`, `scoreFor(kills, damage_dealt, captures, returns, weights)`.
- Two producers compute SCORE with the same two lines: `GameHost::scores()` (`src/unbound/server/game_host.cpp`, feeds `ScoreEntryData::score` of the `k_stats` broadcast) and `scoresFromServer` (`src/unbound/session/local_session.cpp`, feeds `PlayerScore`). `GameServer::matchTopScorer` (`game_server.cpp`) is a third reader, for the match-end subject.
- `GameServer` exposes `stats()`, `modeRules()`, `match()`; `MatchState::agent_kills` is the teamless tally (`unbound/state/match.hpp`), emptied at go-live and on a mode change.
- `src/unbound/ui/scoreboard_layout.hpp`: `k_score` is always the last column; rows sort by score, then kills, then damage dealt (`scoreRowBefore`).
- Comments that say SCORE is `scoreFor`: `src/unbound/net/messages.hpp` (`ScoreEntryData`), `src/unbound/render/session_types.hpp` (`PlayerScore`), `src/unbound/render/view_state.hpp` (`ScoreRow`).

## Design

- Modules: `//src/unbound/server` (the function and one caller), `//src/unbound/session` (one caller); three comment-only header edits in `net` and `render`. No new dependency edge.
- Server-authoritative as before: clients never compute SCORE.
- No number is introduced.

### Public API sketch

`src/unbound/server/game_server.hpp`:

```cpp
    /// \brief The scoreboard's SCORE for `agent_id`.
    /// \detail In a teamless kill-scoring match (modeRules().team_count == 0 and scoring ==
    ///   ScoringKind::k_kills) it is the agent's entry in match().agent_kills, the tally the
    ///   score limit is checked against, or 0 without an entry. In every other mode it is
    ///   scoreFor(kills, damage_dealt, captures, returns, scoreWeightsFor(modeRules().scoring))
    ///   over the agent's stats() entry (world/score_rules.hpp), or 0 for an id without one.
    ///   Agent 0 is a valid id.
    [[nodiscard]] std::int64_t scoreboardScore(std::uint64_t agent_id) const;
```

### Blast radius

- `src/unbound/server/game_server.hpp`: one added const member function; its target's dependents rebuild once, in step 1.
- `src/unbound/net/messages.hpp` (`//src/unbound/net:messages`, 131 dependents of 1275) and the two render headers: comment-only, kept in one last step so a build of steps 1 and 2 stays inside `server` and `session`.
- Size: 7 files (`game_server.hpp`, `game_server.cpp`, `game_host.cpp`, `local_session.cpp`, and the three comment edits), 2 code modules, about 20 coder turns.

### Derived data

None: no wire layout, snapshot, kernel, replay or map change. Recorded `k_stats` messages keep their layout.

## Acceptance criteria

- `GameServer::scoreboardScore` exists with the Doxygen above; `GameHost::scores()` and `scoresFromServer` call it and no longer call `scoreFor` themselves.
- In ffa an agent's `ScoreEntryData::score` equals its `match().agent_kills` entry (0 without one), in warmup, live and intermission alike.
- In tdm, ctf, duel, shootout and roam `ScoreEntryData::score` equals the former `scoreFor` value for the same stats.
- `matchTopScorer` is unchanged.
- The three comments name `GameServer::scoreboardScore` as the source of SCORE.
- `tools/run_tests.sh` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

`GameServer::scoreboardScore(agent_id)`:
- ffa: an agent with banked points, an agent with stats and no points (0), an unknown id (0), agent 0; the value follows `agent_kills` after go-live empties it.
- A team mode and roam: equals `scoreFor` over the agent's stats with the mode's weights; an unknown id gives 0.
- A hand-built team `k_kills` rule set (`team_count 2`): the stats formula, not the tally.
- Smoke: a `GameHost` in ffa with two agents; one kills the other; `scores()` reports the killer's SCORE equal to its `agent_kills` entry and the rows keep their other fields.
- Do not test: the weights of `scoreWeightsFor`, the scoreboard's sort order, column widths.

## Playtest steps

- P-MOD-69 Rabbit points on the board (needs the other three plans landed): `server = rabbit` in `configs/active.cfg`, `./play --host`, `/force bot spawn 0 3`, ready up, hold Tab; at 1280x720 and 1920x1080.
  - Correct: while you carry the flag your SCORE rises by 1 each second and by 10 per kill; without the flag it stays; the first SCORE to reach 300 ends the match and that row is on top.
  - Wrong: SCORE jumps by 100 per kill or moves with damage in ffa.
  - Over-corrected: SCORE in `/force mode tdm` or `ctf` shows small tallies instead of the hundreds and thousands it showed before.

## Sequencing

1. `src/unbound/server/game_server.hpp` and `.cpp`: `scoreboardScore`. `src/unbound/server/game_host.cpp`: `scores()` calls it.
2. `src/unbound/session/local_session.cpp`: `scoresFromServer` calls it.
3. Comment-only: `net/messages.hpp`, `render/session_types.hpp`, `render/view_state.hpp`.

Runs in parallel with PLAN-flag-score-config (disjoint files).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (none).
- [x] Every number has a source (none introduced), and every criterion follows from the rule.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] No geometric, manoeuvre or search premise; derived data listed.
- [x] P-MOD-69 is free once P-MOD-66..68 are taken by the sibling plans; no issue IDs named; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are comment-only and a step of their own; the plan fits the size limit.
- [x] Simulation invariants hold (sim untouched).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
