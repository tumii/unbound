# PLAN-pa12-mod-scoring: spot lines, role points and spot points as server tests (P-MOD-36, -72, -73, -83, -98)

Status: ready
Pair: low (two existing test files and one BUILD target change. The prober ran all three new tests green; there is no product code.)
Backlog source: `docs/plans/PLAN-RUNWAY-playtest-automation.md`, PA-12, MOD route (d). Triage rows P-MOD-36, -72, -73, -83 and -98 are in `docs/reports/2026-12-11-playtest-triage-tables.md`.
Developer, this session: the next PA piece is the PA-12 MOD tests, and this plan is its scoring and spotting group.
Concept sources: none. The rules are the code's: `rules/spotting.hpp`, `rules/spot_report.hpp`, `rules/role_points.hpp`, `rules/match_stats.hpp`, and the `GameServer` contracts.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Five MOD playtest steps ask a host and a joiner to check, by hand, things the server decides:
- spot lines and their words;
- role and spot points on Tab;
- whether those points survive the map's end.

Three of the steps are already fully covered by existing tests. Two need one or two server tests each. This plan adds those three tests and retires the steps. Only the minimap comparison of P-MOD-72 stays human.

## Scope

- In:
  - `GameServerSpotTest.TheLineSaysTheTargetsSteppedSpeedArmorSuitRoleAndArea` (P-MOD-72).
  - `GameServerSpotTest.AnOwnedMarkerTurretsLockPostsTheLineFromItsOwner` (P-MOD-72).
  - `GameServerRolePointsTest.RolePointsStayOnTheScoreboardUntilTheNextGoLive` (P-MOD-98).
  - Retiring P-MOD-36, -73, -83 and -98, and rewriting P-MOD-72.
- Out:
  - any product change;
  - the summary screen's look (route (b), PA-6);
  - the other MOD route (d) steps (see follow-ups).

## Current state (cited)

- `GameServer::spotLines()` (game_server.hpp:960–970) builds each line as `spotLineText(facts)`, with these facts read from the target's **stepped** state:
  - speed: `llround(|velocity|)` in mm/s;
  - `vitals.armor`;
  - `spawn.suit_type`;
  - `agentRole(target)`;
  - `calloutAt(map(), x, y)`.

  Today's tests check the role word, that TDM has no role word, the scope, visibility and cooldown (game_server_spot_test.cc:141–296). No server test checks the speed word, the damage word or the area word.
- The word rules are pure and tested:
  - `spot_report_test.cc`: the speed word per class, the damage-word bands, the documented example lines;
  - `spotting_test.cc`: one spot per held mark, a re-mark at exactly 5 s spots, an owned marker turret spots for its owner (`AnOwnedMarkerTurretSpotsForItsOwner`), a marked teammate spots nothing.

  No server test drives a turret's lock into a line.
- `matchStats()` (game_server.hpp:920–933) says that the map table stays readable through the intermission and warmup, role and spot points included. The table is emptied when the next live phase begins from warmup. `scoreboardScore` adds `extra_points_milli / 1000` from the map table (game_server.hpp:909–918).
  - `GameServerGoLiveStatsTest.OnlyWarmupToLiveZeroesNotTheWayBackToWarmup` (game_server_test.cc:7381) covers the `stats()` rows in TDM.
  - Nothing covers a CTF role-point score across the intermission.
- Covered already, so their steps are retired without new tests:
  - **P-MOD-36**:
    - a laser-marked enemy grabbing the spotter's flag counts one spotted carrier in both tables: `LaserSpottingSmokeTest.ALaserMarkedEnemyGrabbingTheSpottersFlagCountsAsSpotted` (laser_spotting_smoke_test.cc:71);
    - lasering a teammate credits nothing: `FoldMatchStatsStepTest.ALaserMarkOnATeammateCreditsNothing` (match_stats_test.cc:494);
    - summary rows copy the table: `BothTablesReceiveTheSameRowsAndTheBaseIsFoldStepStats` (match_stats_test.cc:646).
  - **P-MOD-73**:
    - a defense kill of a capper reaches the scoreboard: `GameServerRolePointsTest.ACtfScoreboardScoreAddsTheMapTablesExtraPoints`;
    - near-flag kills pay offense in full and flex a third: `FoldMatchStatsRolePointsTest.AKillNearTheEnemyFlagPaysOffenseInFullAndFlexAThird` (match_stats_test.cc:1626) and `AKillNearTheOwnFlagPaysOnFlagInFullAndFlexAThird`;
    - the stand grab pays the capper: `AStandGrabPaysTheCapperTheRowTimesTheSpeedMultiplier`;
    - a carrier kill pays its base: `KillingACarrierPaysTheKillerAndTheAssisterTheirBase`;
    - a capper spot pays the capper spot: `GameServerSpotPointsTest.ACtfSpotOfACapperAddsTheCapperSpot`;
    - the summary score equals the scoreboard rule: `ACtfSummaryRowScoreAddsItsExtraPoints`;
    - the share rule (a flex never out-earns the owner): `RoleSharePercentTest.AllTwentyFivePairsFollowTheShareRule`.
  - **P-MOD-83**:
    - a TDM spot adds the other spot: `GameServerSpotPointsTest.ATdmSpotAddsTheOtherSpotToTheSpottersScore`;
    - a CTF capper spot adds the capper spot: `ACtfSpotOfACapperAddsTheCapperSpot` (game_server_spot_test.cc:254–272).

## Probe

Rounds `probes/pa12-score-1` and `pa12-score-2`, BASE 4901711. The final, cumulative patch is `probes/pa12-score-2/probe.patch`. No fixes were needed. Sanity lines held: the existing `TheCtfLineCarriesTheTargetsPickedRole` and `ACtfSummaryRowScoreAddsItsExtraPoints` passed, and the turret test reproduced round 1's 30 ticks.
- Round 1: the speed-and-area test failed its own setup. The target was grounded, and ground friction had it at 0 mm/s on the spot tick. The other two tests passed:
  - the turret posted its line after 30 ticks;
  - role points of 110 held through 200 intermission ticks and 200 warmup ticks, then read 0 after go-live.
- Round 2: the target is airborne (z 10 m) and moves straight away from the spotter at 40 m/s. It was spotted after 10 ticks at 39872 mm/s. The line read `Spotted fast low Heavy Capper Center` and equalled `spotLineText` of the stepped facts. All 17 + 5 tests in both targets passed.

## Design

### `src/unbound/server/game_server_spot_test.cc` and `game_server_role_points_test.cc` (the coder's, as the conversion itself)

Apply `probes/pa12-score-2/probe.patch` and then remove the probe-only lines:
- every `std::printf("PROBE ...")` statement;
- the `#include <cstdio>` added to each of the two files;
- the `int ticks` counters in the two new spot tests, which only the removed prints read. Keep the loops themselves, with a local `t` as the existing tests use.

Everything else is kept verbatim:
- the new spot-test helper `steppedFactsOf`;
- the `Rig` constructor's new `void (*tweak)(ModeRules&) = nullptr` parameter in the role points test.

The three tests, as a check list for the reviewer:
1. `TheLineSaysTheTargetsSteppedSpeedArmorSuitRoleAndArea`:
   - Setup: a CTF rig with a heavy target B with role capper, reset airborne at z 10 m, moving +x (away from A) at 40 m/s, with armor at a fifth of the heavy's.
   - A holds its laser until the first line.
   - Setup asserts: the speed word and the damage word are not empty.
   - Expect: `lines[0].text == spotLineText(steppedFactsOf(server, b))`.
2. `AnOwnedMarkerTurretsLockPostsTheLineFromItsOwner`:
   - Setup: a CTF rig; a marker turret owned by A on team 1 at (23 m, 4 m, 0.9 m); A's input is empty.
   - Tick until a line comes (setup: A's own laser mark stays empty).
   - Expect:
     - the spot is (A, B);
     - the line is from A with team scope;
     - A sees the line and B does not.
3. `RolePointsStayOnTheScoreboardUntilTheNextGoLive`:
   - Setup: a CTF rig with time limit 8 s, warmup 2 s and intermission 2 s. A is defense and kills B, the capper.
   - Expect:
     - on every intermission tick and every following warmup tick, `scoreboardScore(A)` equals its value right after the kill, which is above A's stats-only score;
     - after the next go-live, A's map-table extra points and `scoreboardScore(A)` are 0.

### `src/unbound/server/BUILD.bazel`

`game_server_spot_test` gains these deps, all from the patch:
- `//src/unbound/rules:speed_class`
- `//src/unbound/rules:spot_report`
- `//src/unbound/world:callout_area`
- `//unbound/kinematics:deployable`
- `//unbound/state:deployable`

`game_server_role_points_test` is unchanged.

### Blast radius

- Test sources and one test target's deps: 0 rdeps.
- 3 files, one module (`src/unbound/server`), about 10 coder turns.

### Derived data

None.

## Acceptance criteria

1. `//src/unbound/server:game_server_spot_test` contains the two new tests and `//src/unbound/server:game_server_role_points_test` contains the third. All three are as in `probes/pa12-score-2/probe.patch`, without `PROBE` prints or `<cstdio>`, and both targets pass.
2. No product source changes (the diff touches only the two test files and `src/unbound/server/BUILD.bazel`).
3. `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

No new public API: the three conversion tests are the deliverable, and the tester adds nothing.

Do not test:
- the word bands and the point table values (pure tests own them);
- the turret's tick count to lock;
- the intermission and warmup lengths.

## Playtest steps

None added. At merge the orchestrator:
- **deletes** P-MOD-36, P-MOD-73, P-MOD-83 and P-MOD-98 (covered as listed in Current state, and by test 3 for P-MOD-98);
- **rewrites P-MOD-72** to what stays human:

"- P-MOD-72 Spot line area words against the minimap (`./play --host`, CTF preset, `bots 0`, a second client `./play --connect 127.0.0.1` on the other team, 3D, 1280x720): the host holds the wrist laser (middle mouse) on the client in three different parts of the map. Words, cooldown, the turret's line, role words and who sees the line are in `src/unbound/server/game_server_spot_test.cc` and `src/unbound/rules/spot_report_test.cc`. Correct: each line's area word names the part of the minimap (north up) where the client stands. Wrong: an area mirrored north-south or east-west against the minimap."

## Sequencing

1. The two test files and the BUILD deps, in one step; it builds and passes on its own.
2. The PLAYTEST edits (the orchestrator's, at merge).

Disjoint from every plan that does not edit these two test files.

## Out of scope / follow-ups

The rest of the MOD route (d) steps, for later PA-12 MOD passes:
- **Server-level pass** (game_server tests):
  - P-MOD-92: promotion builds a default body in the team area;
  - P-MOD-94: suit-cap refusal keeps the role;
  - P-MOD-05: score-limit end;
  - P-MOD-76: M-pick respawn drops the flag;
  - P-MOD-86: roam re-seed;
  - P-MOD-64: shootout losers stay bodiless;
  - P-MOD-81: host as the named winner;
  - P-MOD-79: a stored setting applies on the next map.
- **Tutorial pass** (director and steps tests): P-MOD-10, -18, -39, -74, -75, -87.
- **Loopback pass**: P-MOD-04 (slice-wars rounds), -09 (roster across map change), -44, -60/-61 (shootout), -97.

## Open questions

None.

## Ready checklist (planner)

- [x] No API change; the tests are fixed by the probe patch.
- [x] All three tests ran green (`probes/pa12-score-2`, BASE 4901711), with sanity lines passed and no fixes.
- [x] Coverage claims for the retired steps are cited by test name and line.
- [x] The PLAYTEST rewrite keeps only the minimap comparison, in absolute terms; superseded steps are named.
- [x] Blast radius 0; one module; 3 files.
