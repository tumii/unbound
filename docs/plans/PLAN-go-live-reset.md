# PLAN-go-live-reset: match start clears warmup's deployables and the scoreboard stats

Status: ready
Pair: low
Backlog source: docs/backlog/playtest-findings-11-25.md ("points and stats are not reset after warmup => match start should reset all stats!")
Concept sources: none. The decision is the developer's, recorded in ISSUE 26-11-05-11 ("going live from warmup clears everything warmup produced, so the live phase starts as a clean match: deployables (mines, marker turrets), team scores and per-agent kill tallies, match stats and award inputs").
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

When warmup goes live, the match starts clean: the Tab scoreboard shows zero kills, deaths, damage and score, and no mine or turret placed in warmup is left in the world. Today the scoreboard keeps every number since the map loaded, and warmup deployables stay into live (their owner also starts live short by that many).

## Scope

- In:
  1. `stepMatch`'s go-live (warmup -> live) emits `ClearDeployables`, ahead of `ResetFlags`.
  2. `GameServer::tick` zeroes every `stats()` row on the tick a live phase begins from warmup. The rows stay, so present players stay listed.
  3. Close ISSUE 26-11-05-11.
- Out:
  - Already done, do not touch:
    - team scores, `agent_kills` and `flag_hold_ticks` (reset in `MatchCall::goLive`, `rules/match.cpp:797-805`);
    - the match stats table and the stats memory (reset in `GameServer::tick`, `game_server.cpp:984-987`);
    - full pouches (`RefillPouches` from `beginRound`).
  - Live -> intermission -> next round of a round-based mode: no reset (goLive is not on that path).
  - Pruning departed rows (ISSUE 26-09-21-13 stays).
  - The rabbit verdict (`PLAN-match-winner-ego`).

## Current state (code at `250348b`)

- `src/unbound/rules/match.cpp:797` `MatchCall::goLive`: `countdown_left = 0`, `team_scores = startingScores(rules)`, `agent_kills.clear()`, `flag_hold_ticks.clear()`, edit `ResetFlags{}`, then `beginRound()`. `beginRound` emits `RefillPouches{}`. For slice wars it may add `AddDeployable{protector}` after that.
- `ClearDeployables` (`rules/match.hpp:47`, "every deployable removed, without events") exists; slice wars emits it at a round reset.
- `src/unbound/server/game_server.cpp`:
  - l. 931 `foldStepStats(m_stats, events, m_world.agents)` runs on every tick, warmup included.
  - `m_stats` is emptied only in `resetWorld` (l. 104).
  - l. 984-987 (after `stepMatch`): on a non-live -> live edge it resets the match table when the phase came from warmup, and clears the stats memory.
  - `applyEdits(match_step.edits)` (l. 1002) applies the edits in list order (l. 150).
- The Tab scoreboard reads `stats()`: `GameHost::scores()` (`game_host.cpp:315`) and `local_session.cpp:111`. Its SCORE is `GameServer::scoreboardScore`: in teamless k_kills the banked tally (already reset), otherwise `scoreFor` over the `stats()` row. So outside ffa, the scoreboard keeps warmup and earlier-match numbers. That is the finding.
- `GameHost::respawnForLive` (`game_host.cpp:226`, called at l. 1620 after `m_server.tick`) respawns hosted bodies at go-live. `resetAgent` trims a body's pouch by its owner's live deployables. With the deployables already cleared by the tick's edits, it trims nothing. The code link `// ISSUE 26-11-05-11` sits at `game_host.cpp:225`.
- `docs/PLAYTEST.md:1290` (P-MOD-56) says "Known and expected until issue 26-11-05-11 lands: warmup mines stay into live".

## Design

- `rules/match.cpp` `goLive`: `m_out.edits.emplace_back(ClearDeployables{});` before `ResetFlags{}`. The edit order of a go-live becomes `ClearDeployables, ResetFlags, RefillPouches[, AddDeployable protector]`, so slice wars' protector survives. Rewrite the go-live sentence of `stepMatch`'s Doxygen accordingly.
- `server/game_server.cpp`: inside the existing `if (phase_before == MatchPhase::k_warmup)` branch at l. 985, also set every `m_stats` value to `PlayerStats{}` (keys kept). The step folded at l. 931 on that same tick is discarded with the rest. Rewrite the `stats()` Doxygen.
- Delete the `// ISSUE 26-11-05-11` line at `game_host.cpp:225` and the issue file `docs/issues/low-26-11-05-11-go-live-clears-warmup-state.md`.
- No new dependency, no wire, snapshot, kernel or config change. `stepWorld` is untouched; `stepMatch` stays pure.

### Public API sketch

```cpp
// src/unbound/rules/match.hpp, stepMatch \detail, the go-live sentence becomes:
///        ... Going live sets countdown_left = 0 and first resets team_scores to
///        startingScores(rules), clears agent_kills and flag_hold_ticks, then emits
///        ClearDeployables and ResetFlags, in that order (every mode, continuous and
///        round-based), before the round start's edits (RefillPouches, then slice wars'
///        protector AddDeployable when it applies).

// src/unbound/server/game_server.hpp, stats() Doxygen, appended:
///   On the tick a live phase begins from k_warmup (the phase before the tick's stepMatch was
///   k_warmup and after it k_live) every row is set to PlayerStats{} after that tick's fold:
///   the ids stay (a present or departed player keeps a row of zeros), and the numbers count
///   from the next tick on. No other phase change touches them; resetWorld empties the table.
StatsTable const& stats() const { return m_stats; }
```

`scoreboardScore`'s contract is unchanged. It follows from `stats()`.

### Blast radius

| Header | Target | rdeps (of 1645) |
|---|---|---|
| `src/unbound/rules/match.hpp` (Doxygen only) | `//src/unbound/rules:match` | 106 |
| `src/unbound/server/game_server.hpp` (Doxygen only) | `//src/unbound/server:game_server` | 94 |

4 production files (2 `.cpp`, 2 Doxygen-only headers) plus the issue file and its code link. 2 modules. About 25 coder turns.

### Derived data

None: no snapshot, kernel hash, replay, wire, map or config change (checked: `ClearDeployables` already exists in `WorldEdit`, and `m_stats` is not serialized).

## Acceptance criteria

1. `MatchCall::goLive` emits `ClearDeployables` immediately before `ResetFlags` (diff), and `stepMatch`'s Doxygen states the order.
2. After the tick that goes live from warmup, every `GameServer::stats()` entry equals `PlayerStats{}`, and every id present before is still a key (test).
3. A deployable placed in warmup is absent from `state().deployables` after the go-live tick, in a continuous mode and a round-based one (test).
4. In slice wars the go-live tick keeps the protector `AddDeployable` emitted after `ClearDeployables` (edit-order test).
5. `docs/issues/low-26-11-05-11-go-live-clears-warmup-state.md` and the `ISSUE 26-11-05-11` code link are gone (`grep -rn 26-11-05-11 src` is empty).
6. The merge gates in CLAUDE.md pass.

## Test contract

- `stepMatch`:
  - Warmup -> live (continuous tdm; ffa; round-based duel): the edits contain `ClearDeployables` directly before `ResetFlags`, and `RefillPouches` after them.
  - Slice wars with a defending front: `ClearDeployables` precedes the protector's `AddDeployable`.
  - Intermission -> next round of a duel (not through warmup): no `ClearDeployables` from go-live. A slice-wars round reset still emits its own, as before.
  - A warmup step that does not go live: no `ClearDeployables`.
- `GameServer::tick`:
  - Two agents fight in warmup (kills, damage), then warmup goes live (`warmup_s` elapsed, no counting humans, or `ForceReady`). On the go-live tick every `stats()` row is `PlayerStats{}`, the ids are kept, and a kill on a later live tick counts 1.
  - A live -> intermission -> warmup edge does not zero the rows; the next warmup -> live does.
  - `scoreboardScore` of a tdm agent is 0 right after go-live.
- Hosted (`GameHost`), smoke: a mine placed in warmup by a joiner is gone after go-live, and the respawned joiner's arm pouch is full (equals its loadout's full pouch, not a literal count).
- Do not test: pouch sizes, the warmup duration, the exact tick of going live beyond "the go-live tick".

## Playtest steps

P-MOD-82:
- Host `./play --host` on `drop` in tdm, with one client, and fight in warmup: kills, damage, and a mine and a marker turret placed. Then `/ready` on both.
- Correct: after "GO" the Tab scoreboard reads 0 in every column for both players, and the mine and turret are gone. The mine-layer has a full pouch.
- Wrong: warmup kills or damage still on Tab, or the mine still there.

P-MOD-56's line "Known and expected until issue 26-11-05-11 lands: warmup mines stay into live and their owner starts short by that many" is deleted (orchestrator).

## Sequencing

1. `rules/match.{hpp,cpp}`: the `ClearDeployables` edit and the Doxygen. Green on its own.
2. `server/game_server.{hpp,cpp}`: zero `m_stats` on the warmup -> live edge, Doxygen. Remove the code link in `game_host.cpp` and the issue file.

It shares `rules/match.cpp` and `server/game_server.cpp` with `PLAN-match-winner-ego`. The edits are disjoint, but run the two one after the other, not side by side.

## For the orchestrator

- `docs/status/modes.md` line 7: "warmup deployables, scores and stats still carry into live (ISSUE 26-11-05-11)" becomes "going live from warmup clears deployables, zeroes the scoreboard stats and kill tallies, and refills pouches".
- P-MOD-82 assumes `PLAN-match-winner-ego` took P-MOD-81.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`; no precondition.
- [x] No numbers beyond existing constants.
- [x] Current-state claims cited from code at `250348b`.
- [x] No geometric premise; derived data checked (none).
- [x] P-MOD-82 free; ISSUE 26-11-05-11 and 26-09-21-13 exist.
- [x] No new dependency edge.
- [x] Blast radius filled in; 4 files, 2 modules.
- [x] `stepWorld` untouched; `stepMatch` pure.
- [x] Criteria and test contract cover every In line.
- [x] Open questions empty.
