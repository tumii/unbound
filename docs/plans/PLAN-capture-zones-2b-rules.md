# PLAN-capture-zones-2b-rules: the match owns zones by their flags

Status: ready
Branch: feature/capture-zones
Pair: normal
Backlog source: none; the developer's request is quoted in `docs/plans/PLAN-RUNWAY-capture-zones.md`
Concept sources: `guidance/unbound - gametypes.csv` row "spawn zones, usually approx 25% of the map close to your base; for 9v9 capturable side bases and thus spawn zones" (no deviation file touches it)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

In CTF the flag of a neutral side base stands in the world, and bringing it home gives the team the zone and its spawn area. Going live from warmup makes every such zone neutral again. A zone capture changes no score and no player's stats (runway decision 1).

## Scope

In:
- CTF seeds the zone flags; every other mode leaves them out.
- `MatchState::zone_owners` follows the zone flags' owners.
- Zone flags count for no score, no stat, no role point, no flag denial, no pass or return distance, no overtime extension, and do not use up an announced grab.

Out:
- Refusing a spawn or aborting a running one, sending the match state at once: piece 3.
- Colours, markers, event-log and announcer wording: piece 4. Until then a zone flag shows and reads as the MERC flag (team 0).
- Replay highlights (a zone capture is a highlight like any capture).
- Score or stats for a zone capture: none for now by the developer's word; he may add some later, in a plan of its own.

## Current state

After `PLAN-capture-zones-2-flag.md`: `isZoneFlag(flag)`, `FlagSpawn::zone_index`, `FlagLive::owner_team` and `FlagEvent::zone_index` exist; a capture sets `owner_team`.

- `src/unbound/server/flag_presence.cpp`: `flagSeedFor(rules)` gives `k_numbered` for ctf, slice_wars and roam, `k_merc` for the flag-scoring presets (rabbit, ftdm), else `k_none`; `seededFlags` keeps flags by `spawn.team_id` alone.
- `src/unbound/server/game_server.cpp`: `setModeRules` calls `resetFlags()` only when `flagSeedFor` differs, so roam -> ctf keeps the flags (`game_server_flag_presence_test.cc` pins it). `resetFlags` replaces the flags by `seededFlags`. `tick` calls `stepMatch` with the stepped world as `ctx.world`, takes `next`, then applies the edits, so a `ResetFlags` reaches the flags after the owners were read. `tick` also erases a speaker's `m_grab_calls` entry on every `k_grabbed`.
- `src/unbound/server/game_host.cpp`: on the go-live tick `respawnForLive()` picks spots with `m_server.zoneOwners()` right after that tick.
- `src/unbound/rules/match.cpp`: `setModeRules` sets `zone_owners` to the authored owners (0 for every flag zone, by the bake check); `goLive` emits `ResetFlags`; `step` banks every `k_captured` under `ScoringKind::k_captures`; `carriedFlags()` lists every carried flag for `overtimeVerdict` and `decidingFlagHeld`, which would treat a carried team-0 flag as deciding. `step` returns early for `k_roam`.
- `src/unbound/rules/stats.cpp` `foldStepStats` counts captures and returns from the events; `match_stats.cpp` reads flags in `foldCarry`, `nearFlag` and `foldFlags`; `event_distances.cpp` keeps one throw memory per flag team and finds a returned flag by team; `src/unbound/server/flag_denials.cpp` finds a flag by team.
- No issue file is closed.

## Design

- **Zone flags are invisible to scoring.** Event readers test `event.zone_index != k_flag_no_zone`, flag readers `isZoneFlag(flag)`. With zone flags skipped, the lookups by team stay unambiguous.
- **Owners.** One block at the end of `MatchCall::step`, after `advanceClock()`, writes them (rule in the sketch). It tests `m_out.edits` for a `ResetFlags`, because the flags in `ctx.world` still hold the old owners then.
- **Mode change.** `GameServer::setModeRules` asks the new `flagSeedChanges(map, from, to)` instead of comparing `flagSeedFor`. On a map without a linked stand it gives today's answer.
- A `setModeRules` that keeps the flags (ctf to ctf) leaves the zone owners at the authored 0 until the next tick reads the flags again; that is accepted and documented.
- Dependency edges: `//src/unbound/server:flag_presence` and `//src/unbound/rules:match_stats` gain `//unbound/kinematics:flag`; `rules:stats` and `rules:event_distances` gain `//unbound/game:flag`. All are existing module edges. No wire, config or key change.

### Public API sketch

`src/unbound/server/flag_presence.hpp`:

```cpp
/// \brief Whether a match under `rules` puts the zones' flags in play: `rules.kind` is
///   ModeKind::k_ctf. Pure; total.
[[nodiscard]] bool seedsZoneFlags(ModeRules const& rules);

/// \brief Whether seededFlags(map, to) keeps other stands than seededFlags(map, from) by rule:
///   flagSeedFor differs, or seedsZoneFlags differs and `map` has a flag stand linked to a zone
///   (`MapObjective::zone_index >= 0`).
/// \detail On a map without a linked stand it is exactly `flagSeedFor(from) != flagSeedFor(to)`,
///   also when neither seeds any flag of that map. Pure.
[[nodiscard]] bool flagSeedChanges(GameMap const& map, ModeRules const& from, ModeRules const& to);

/// \brief The flags a match on `map` under `rules` starts with: initialFlags(map), zone flags
///   (isZoneFlag) kept exactly when seedsZoneFlags(rules), every other flag filtered by
///   flagSeedFor(rules) -- k_numbered keeps flags whose team_id is not k_merc_team, k_merc keeps
///   only team-0 flags, k_none keeps none.
/// \detail as today; every kept flag is at home and owned by nobody (`owner_team` 0).
[[nodiscard]] std::vector<FlagState> seededFlags(GameMap const& map, ModeRules const& rules);
```

`src/unbound/rules/match.hpp`, `stepMatch`:

```
step 5, k_captures: banks every k_captured of a flag that captures no zone (zone_index ==
  k_flag_no_zone) into the event's agent_team; a zone capture banks nothing in any mode.
overtime: a carried zone flag is never deciding (it is not passed to overtimeVerdict or
  decidingFlagHeld).
8. Zone owners, last, in every mode but k_roam (step 4 returned): for each flag of ctx.world.flags
   with z = spawn.zone_index in [0, zone_owners.size()): zone_owners[z] = 0 when this step's edits
   hold a ResetFlags (the flags go home unowned after the step), else the flag's live.owner_team.
   Entries without such a flag keep their value.
applyMatchAction SetModeRules, zone owners: unchanged (authored); add "a flag that stays in the
  world gives its zone its owner back on the next stepMatch".
```

`src/unbound/server/game_server.hpp`:
- `setModeRules`: the paragraph "When `flagSeedFor(rules)` differs ..." becomes "When `flagSeedChanges(map(), <rules before>, rules)`".
- `zoneOwners()`: "the authored owners, except: in slice wars `k_zone_closed` everywhere but the front; in CTF each zone whose flag is seeded has that flag's owner".
- `setZoneOwners`: "in CTF the entry of a zone whose flag is seeded is overwritten by the next tick".
- `teamScores()`: "a zone capture adds nothing". `grabCallZero`: "any enemy flag that captures no zone".

`src/unbound/rules/stats.hpp` `foldStepStats`: "A flag event with a `zone_index` credits nothing and creates no row." One sentence of the same meaning in `unbound/state/stats.hpp` is not needed; leave that header alone.

`src/unbound/rules/match_stats.hpp` `foldMatchStatsStep`, a paragraph before the numbered rules: "Zone flags (`isZoneFlag`) and their events do not exist for this fold: they are skipped in 0b, in every 'near flag' test, and in all of step 4, passes included. Their events still reach 0 (foldStepStats), which skips them too."

`src/unbound/rules/event_distances.hpp`, first line of rule 4: "an event with a `zone_index` other than `k_flag_no_zone` gives 0 and changes no memory".

`src/unbound/server/flag_denials.hpp`, rule 1: "an event of a zone flag gives none".

### Blast radius

Dependents, at 7047ed60f: `rules:event_distances` 205, `rules:match` 203, `server:flag_presence` 195, `rules:stats` 193, `rules:match_stats` 191, `server:flag_denials` 191, `server:game_server` 189. No header under `unbound/` changes.
Size: 16 files with two `BUILD.bazel`, all in `src/unbound/rules` and `src/unbound/server`, most with a one-line condition and its Doxygen; about 60 coder turns.

### Derived data

None: no layout, version, kernel, map or table change. Both kernel hashes stay.

## Acceptance criteria

1. In CTF on `ubdev_side_base` the world has three flags, one of them a zone flag; in roam two, in tdm none.
2. After a zone capture tick `zoneOwners()` holds the capturer's team for that zone in the same tick, and `team_scores` is unchanged.
3. On the tick a CTF match goes live, `zoneOwners()` is 0 for every zone with a flag, and every zone flag is at home with `owner_team` 0.
4. A CTF match whose clock runs out while a zone flag is carried ends or enters sudden death exactly as if no flag were carried.
5. `PlayerStats::captures`, `PlayerStats::returns`, every `MatchStatsRow` field and `flagDenials()` are unaffected by zone flags and their events.
6. rabbit and ftdm seed, score and count their MERC flag as today.
7. The existing tests of `flag_presence`, `game_server_flag_presence`, `match`, `stats`, `match_stats`, `event_distances` and `flag_denials` pass unedited.

## Test contract

- `seedsZoneFlags`: every `ModeKind` preset; true for ctf alone.
- `seededFlags`, on a map with stands of team 1, team 2, an unlinked and a linked team 0: ctf keeps 1, 2 and the linked one; slice_wars and roam 1 and 2; rabbit and ftdm the unlinked one; tdm, duel and ffa none. Order is the objectives' order.
- `flagSeedChanges`: roam/ctf with and without a linked stand; ctf/ctf; ctf/rabbit; tdm/duel; symmetric in its two rules.
- `GameServer::setModeRules`: roam -> ctf on a map with a linked stand re-seeds and frees a carrier; ctf -> roam removes the zone flag and leaves the zone at its authored owner over the next ticks.
- `stepMatch`:
  - zone owners: owner 0, 1, 2 of a zone flag in warmup, live and intermission; a capture zone beside it keeps its owner; a flag whose `zone_index` is at `zone_owners.size()` changes nothing; a step that goes live gives 0 although the flag in `ctx.world` is owned;
  - scoring: a zone capture under ctf banks nothing, a team-flag capture in the same step banks one;
  - overtime: one capture behind at the time limit with only a zone flag carried: the match ends; with the enemy team flag carried: flag held; tied: sudden death.
- `foldStepStats`: zone capture and zone return by an agent: no count and no row from it; the same events without a zone count as before.
- `foldMatchStatsStep`: a stand grab, a throw and catch, and a capture of a zone flag leave rows and `last_carry` untouched; a kill beside a zone flag and far from every team flag gets no near-flag count or credit; killing a zone-flag carrier is no carrier kill. Each with a team flag as the counterexample.
- `foldEventOrigins`: a zone flag's throw, catch and return give 0 and leave a remembered MERC throw in place.
- `findFlagDenials`: the grab of a dropped zone flag beside an enemy gives none; the same without a zone gives one.
- `GameServer::grabCallZero`: grabbing a zone flag keeps the announced time; grabbing the enemy flag erases it.
- Smoke scenario, `GameServer` on the loaded `//maps:ubdev_side_base` in ctf: an agent of team 1 placed at its team's stand gets the zone flag through `stageFlagCarry(0, id)`; one tick later zone 0 is owned by team 1, and `spawnPickRefusal` (`rules/spawn_select.hpp`) at the anchor of the spawn zone linked to zone 0 gives `k_none` for team 1 and `k_outside_zone` for team 2. An agent of team 2 does the same at its stand: the answers swap. Scores and captures stay 0 throughout. In a second run the capture happens in warmup and the zone is neutral again on the tick the match goes live.
- Do not test: event-log texts, sounds, colours, message timing to clients.

## Playtest steps

None: the tests cover everything here, and what a player sees of it comes with pieces 3 and 4. Supersedes none.

## Sequencing

Each step builds on its own and ends in a commit.

1. Rules that skip zone flags: `stats`, `match_stats`, `event_distances`, `flag_denials`, the `k_captures` bank and `carriedFlags()` in `match.cpp`, with their Doxygen and deps.
2. Zone owners in `stepMatch`, with its Doxygen.
3. `flag_presence.hpp/.cpp` and `GameServer` (`setModeRules`, the grab-call erase, the comments). Last, because it puts the flags into play.

Steps 1 and 2 touch only `src/unbound/rules` and `flag_denials`; none may run beside another plan that edits `match.cpp`, `match_stats.cpp` or `game_server.cpp`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan (pieces 1 and 2 from their plans).
- [x] Geometric, manoeuvre or search premises: none; derived data is listed.
- [x] Playtest steps: none needed.
- [x] Playtest and issue IDs: none used; no "with tests" in coder steps.
- [x] No new module edge; no include cycle.
- [x] Blast radius filled in; no shared header changes; two modules, 16 small edits.
- [x] Simulation invariants hold: nothing in `stepWorld` changes.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
