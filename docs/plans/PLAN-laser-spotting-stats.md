# PLAN-laser-spotting-stats: wrist-laser marks credit spotted carriers

Status: ready
Pair: low
Backlog source: docs/backlog/game-modes-and-scoring.md, accumulated stat "Spotted carriers: marked enemies that later grabed the own flag (once roles are there, this always counts for enemy Capper)"; the developer's request to bring player-on-player tracking into the stats, scoped with him to this issue only (no new stats). Closes ISSUE 26-10-28-11.
Concept sources: guidance/unbound - core features.csv row ",""...being a spectator """"e-sport"""""",implies good observer/replay support" (stats from authoritative state); no guidance/deviation-*.md touches it.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The sim now resolves every shown wrist laser into `AgentLook::laser_mark` each tick, on the server too. The match-stats spotting step still reads only marker-turret marks, so a player who keeps a laser on an enemy who then grabs that player's flag gets no credit. After this plan a laser mark adds the lasering agent to the marked life's spotters exactly as a turret mark adds the turret's owner, and a spotter is credited once per (spotter, life), whatever the mark came from.

## Scope

- In: step 3 of `foldMatchStatsStep` (`rules/match_stats.cpp` `foldSpotting`) also reads `in.after.agents[i].live.look.laser_mark`; `LifeRecord::spotters` documentation; the Doxygen of `foldMatchStatsStep` step 3; delete ISSUE 26-10-28-11's file and its code link.
- Out (non-goals and follow-ups):
  - New stats (spot assists, time tracked, marks per life) and awards: not wanted now.
  - The marker turret rule, the sim's `laser_mark` resolution, knowledge, rendering.
  - ISSUE 26-10-28-13 (a flag grabbed in warmup earns no carrier credit) and ISSUE 26-10-28-14 (naming): unchanged.

## Current state

- `unbound/state/agent.hpp` `AgentLook::laser_mark` (`std::optional<std::uint64_t>`): written by `stepWorld`'s marker pass for every agent with `armor > 0` and `laserShown`, the raw first agent the laser rests on, of any team; empty otherwise. Serialized, so the server, its replays and every client hold it.
- `src/unbound/rules/match_stats.hpp` `foldMatchStatsStep` `\detail` step 3: "Spotting: each deployable of `in.after` with `marked_agent` set adds its owner to `lives[marked].spotters` when the owner is an enemy of the marked agent." Step 4a credits each spotter in `lives[g].spotters` whose team == the grabbed flag's team, once per life via `spotters_credited`, adding `spotted_carriers += 1` in both tables.
- `src/unbound/rules/match_stats.cpp` ~line 204 `foldSpotting`: the deployable loop, with the link comment `// ISSUE 26-10-28-11 wrist-laser marks credit no spotting`. Helpers `isEnemy(in.match, a, b)` and `teamOf` are in the same file.
- `unbound/state/match_stats.hpp` `LifeRecord::spotters` doc: "marker owners that marked it this life".
- Tests: `src/unbound/rules/match_stats_test.cc` ~lines 400-460 (`AMarkedEnemyGrabbingTheSpottersFlagCountsOnce`, `ASecondGrabInTheSameLifeIsNotSpottedAgain`, `ANewLifeIsSpottedAgain`, `AMarkerOnAnAllyCreditsNothing`) build `WorldState`s by hand and set `marked_agent`.
- `rules` never depends on `physics` (`scripts/dependency_rules.txt` ~line 730), so rules tests set `laser_mark` by hand; `server` steps the sim.
- STATUS "Game modes" says "spotting (marker turrets only)"; the orchestrator rewrites it on landing.

## Design

- No new module, file, dependency edge, wire or snapshot change; `stepWorld` and the kernel hash are untouched (the fold is server-side bookkeeping).
- `foldSpotting`: after the deployable loop, `for (PlayerState const& agent : in.after.agents)`: skip when `!agent.live.look.laser_mark`; `marked = *laser_mark`; skip unless `isEnemy(in.match, agent.spawn.agent_id, marked)`; `memory.lives[marked].spotters.insert(agent.spawn.agent_id)`. Agents in `in.after` order (sorted by id); the result is a set, so order does not matter. `laser_mark` is only set for a live, laser-showing agent, so the fold adds no gate of its own.
- A mark on an agent that is absent from `in.after.agents` cannot happen (the mark is resolved against `next.agents`); step 6's pruning stays as is.
- Remove the `ISSUE 26-10-28-11` comment and delete `docs/issues/low-26-10-28-11-laser-spotting-uncredited.md`.

### Public API sketch

```cpp
// src/unbound/rules/match_stats.hpp, foldMatchStatsStep \detail, step 3 replaced by:
///   3. Spotting: each deployable of `in.after` with `marked_agent` set adds its owner, and each
///      agent of `in.after` with `live.look.laser_mark` set adds itself, to
///      `lives[marked].spotters` when that spotter is an enemy of the marked agent. A turret mark
///      and a laser mark by the same agent on the same life are one spotter.
void foldMatchStatsStep(MatchStatsTracker& tracker, StatsStepInputs const& in);

// unbound/state/match_stats.hpp
struct LifeRecord {
    // ...
    std::set<std::uint64_t> spotters;  ///< enemies whose marker turret or wrist laser marked it
                                       ///< this life
    // ...
};
```

## Acceptance criteria

- An agent whose `laser_mark` names an enemy at some tick of that enemy's life, followed later in the same life by that enemy grabbing a flag of the lasering agent's team, gives the lasering agent `spotted_carriers` + 1 in the match and the map table.
- A laser mark on a teammate, or on an agent of a third team that grabs a flag of yet another team, credits nothing.
- A turret mark and a laser mark by the same agent on the same life credit once; a second grab in the same life credits nothing more; a new life must be marked again.
- Marker-turret spotting behaves exactly as before (existing tests unchanged).
- `rg -n '26-10-28-11' src docs` finds nothing; the issue file is deleted.
- `tools/run_tests.sh` and the four merge gates green.

## Test contract

- `foldMatchStatsStep` (`rules/match_stats_test.cc`, mirroring the turret tests), classes:
  - laser mark on an enemy, the enemy grabs the spotter's team flag in a later fold: credited once (both tables);
  - laser mark only in an earlier fold, cleared before the grab: still credited (spotters last the life);
  - laser mark on a teammate: no credit;
  - three teams: the mark's target grabs a third team's flag: no credit for the spotter;
  - the same agent marks by turret and by laser: one credit;
  - the marked agent dies (absent from `after`) and respawns, then grabs without a new mark: no credit.
- Smoke (`src/unbound/server/`, beside the existing match-summary tests in `game_host_test.cc` or a `game_server` test): a CTF match in live, agent A holds its wrist laser on enemy B through `stepWorld` until A's `laser_mark` equals B's id, then B grabs A's team flag; the `k_map` or match summary row of A has `spotted_carriers` 1. If no existing harness reaches a live CTF grab within reasonable setup, build the world states by hand in the server test and drive `GameServer`'s fold, but keep `stepWorld` producing the `laser_mark`.
- Do not test: the order of `spotters`, internal memory beyond the credited counts.

## Playtest steps

- P-MERC (or the CTF stats steps in PLAYTEST.md): `./play --host` on a CTF map, a joiner on the other team. Host holds the wrist laser (Left Shift) on the joiner for a second, then lets go; the joiner grabs the host's flag. At map end the summary shows the host with one spotted carrier. Wrong: zero. Over-corrected: a spotted carrier for lasering a teammate who grabbed an enemy flag.

## Sequencing

1. `match_stats.cpp` `foldSpotting` laser loop, Doxygen in both headers, issue file and link removed, rules tests. Builds alone.
2. Server smoke test. Builds alone.

Disjoint from every other ready playtest plan.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
