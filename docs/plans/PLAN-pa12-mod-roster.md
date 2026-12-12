# PLAN-pa12-mod-roster: promotion body, team switch and shootout intermission (P-MOD-92, -94, -64)

Status: ready
Pair: low (one test added to an existing file; the prober ran it green and the whole target stayed green; no product code)
Backlog source: `docs/plans/PLAN-RUNWAY-playtest-automation.md`, PA-12, MOD route (d), the server rules pass. Triage rows P-MOD-92, -94 and -64 are in `docs/reports/2026-12-11-playtest-triage-tables.md`.
Concept sources: none. The rules are the code's: `GameHost` promotion and team requests, and `GameServer` shootout bodies.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Three MOD steps ask a host and joiners to check rules the server decides:
- what body a promoted duel entrant gets;
- whether a refused team switch keeps the role;
- whether shootout losers stay bodiless.

This plan adds the one missing test (P-MOD-92), deletes P-MOD-94 (its scenario cannot happen) and cuts P-MOD-64 to the one client clause no test covers.

## Scope

- In:
  - `GameHostForfeitTest.APromotedEntrantWithNoPickGetsTheDefaultLoadoutInItsTeamsZone`;
  - the PLAYTEST edits below.
- Out:
  - product changes;
  - the test file's shared `makeHost` factory (see follow-ups);
  - the other server-rule steps (P-MOD-05, -76, -79, -81, -86; see follow-ups).

## Current state (cited)

- **Promotion without a pick** (`game_host.hpp:396–405`, `game_host.cpp:324–336`): an entrant promoted with no spawn request on record gets `defaultLoadout` of the first `k_unpicked_entrant_suits` entry (`{medium, light, heavy}`, game_host.hpp:117) that `spawnRefusalFor` does not refuse, at `defaultSpawnRequest` of its team, placed by `selectSpawn`.
  - Duel allows only the medium (`suit_cap_thirds = {0, 3, 0}`, game_mode.hpp:215).
  - Today's test `GameHostForfeitTest.AnEntrantPromotedWithNoSpawnPickOnRecordGetsADefaultBody` (game_host_test.cc:5651) checks only that a body exists in a suit the duel allows, on a flat map without spawn zones.
- **Fresh host bodiless:** `LoopbackHarnessTest.HostHasNoTeamAndNoBodyAtStart` (tests/loopback/loopback_harness_test.cc:126).
- **P-MOD-94's premise is wrong.**
  - `GameHost::applyTeamRequest` (game_host.cpp:1589–1627) runs `GameServer::assignTeam`. That checks only that the team exists in the mode (game_server.hpp:539–551), and no suit cap refuses a switch; the cap applies at spawn (`spawnRefusalFor`).
  - A light player on a team whose light cap is full therefore switches, loses its body (no body survives a team switch) and takes the new role. The "light cap refuses the switch" scenario cannot happen.
  - The real rule, that a refused switch keeps the role on the current team, is covered by `GameHostRoleTest.ARefusedTeamSwitchKeepsTheRoleOnTheCurrentTeam` (game_host_test.cc:7694).
- **P-MOD-64 is covered except for one client clause:**
  - the losing fighter gets no body in the intermission: `GameServerShootoutTest.InTheIntermissionTheLosingTeamsLastFighterGetsNoBody` (game_server_test.cc:6266);
  - after a draw nobody gets one: `InTheIntermissionAfterADrawNobodyGetsABody` (:6308);
  - fighters stand fresh at each round: `GameHostShootoutTest.FightersStandFreshAtEachRoundAndAReplacementLeavesTheSurvivorAlone` (game_host_test.cc:7308);
  - a fresh body is in the timed spawn hold: `AFreshFighterBodyIsInTheSpawnFactorysTimedHold` (:7385);
  - a front entrant's spectate request is a plain spectate: `AFrontEntrantsSpectateRequestIsAPlainSpectate` (:7480);
  - the button word is "spectate" in shootout: `JoinFlowTest.NobodyIsADuelistInShootoutAndTheButtonSpectates` (ui/join_flow_test.cc:487).

  Not covered: what the dead player's client shows during the intermission.

## Probe

Rounds `probes/pa12-host-1` and `pa12-host-2`, BASE 41198d8. The final patch is `probes/pa12-host-2/probe.patch` (round 2 replaces round 1; it is not cumulative).
- Round 1 used the file's `makeHost` factory (game_host_test.cc:3146). That factory drops the loadout's weapons and passes y as z, so its weapons check compared against a test artefact. The suit and zone checks passed.
- Round 2 uses a recording factory that keeps the loadout and places the body at (x, y). Results:
  - the promotion made exactly one factory call;
  - the loadout equalled `defaultLoadout(k_unpicked_entrant_suits[0])`;
  - the body stood on team 2 at (5000, 0) mm, inside team 2's zone;
  - the whole `game_host_test` target passed, 179 of 179;
  - sanity line: `AnEntrantPromotedWithNoSpawnPickOnRecordGetsADefaultBody` passed.

## Design

### `src/unbound/server/game_host_test.cc` (the coder's, as the conversion itself)

Apply `probes/pa12-host-2/probe.patch`. Then remove the `std::printf("PROBE ...")` statement and the `#include <cstdio>` it added. Everything else is kept verbatim: the test sits at file scope right after `insideTeamSpawnZone`.

Flow, as a check list for the reviewer:
1. Setup:
   - The map is `twoSpawnZoneMap()`, with a team-1 zone at (−5 m, 0) and a team-2 zone at (5 m, 0).
   - A GameHost runs `hostDuelRules(600)` with a spawn factory that records every `Loadout` it receives and places the body at (x, y).
   - Joiners A and C both ask for team 2 in a medium.
2. After one tick:
   - A holds a duelist slot and C waits;
   - `changeMap` clears every pick;
   - after 5 ticks the match is in warmup and C has no body.
3. A spectates, which in warmup is a forfeit. Expect:
   - C is promoted and gets a body;
   - the factory was called exactly once (setup);
   - C's team is numbered (setup);
   - the loadout the factory got has suit `k_unpicked_entrant_suits[0]` and weapons `defaultLoadout(that suit).weapons`;
   - C's body is inside a spawn zone of its own team (`insideTeamSpawnZone`).

### BUILD

No change.

### Blast radius

- One test source: 0 rdeps.
- 1 file, one module (`src/unbound/server`), about 8 coder turns.

### Derived data

None.

## Acceptance criteria

1. `//src/unbound/server:game_host_test` contains `GameHostForfeitTest.APromotedEntrantWithNoPickGetsTheDefaultLoadoutInItsTeamsZone`, as in `probes/pa12-host-2/probe.patch`, without the `PROBE` print or `<cstdio>`. The target passes.
2. The diff touches only `src/unbound/server/game_host_test.cc`.
3. `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

No new public API: the conversion test is the deliverable, and the tester adds nothing.

Do not test:
- the order of `k_unpicked_entrant_suits` as literals;
- the zone radius;
- the tick counts.

## Playtest steps

None added. At merge the orchestrator:
- **deletes P-MOD-92.** The promotion body is covered by the new test, and the fresh-host clause by `LoopbackHarnessTest.HostHasNoTeamAndNoBodyAtStart`.
- **deletes P-MOD-94.** Its scenario cannot happen (see Current state); the rule it meant is covered by `GameHostRoleTest.ARefusedTeamSwitchKeepsTheRoleOnTheCurrentTeam`.
- **rewrites P-MOD-64** to:

"- P-MOD-64 Shootout loser's screen in the intermission: `./play --host` on `drop`, server config `game_mode = shootout`, `intermission_s = 8`; one joiner on the other team, one player per team; both `/ready`. Kill the enemy fighter. Bodies, spawn holds, the draw case and the spectate button are in `src/unbound/server/game_server_test.cc` (`GameServerShootoutTest`), `game_host_test.cc` (`GameHostShootoutTest`) and `src/unbound/ui/join_flow_test.cc`. Check by eye on the dead player's client: through the 8 s intermission it shows no "spawning" text and no spawn orb, and at the ROUND banner it stands in a fresh body. Wrong: a "spawning" text or a countdown during the intermission."

## Sequencing

1. The test, in one step; it builds and passes on its own.
2. The PLAYTEST edits (the orchestrator's, at merge).

`PLAN-pa12-mod-scoring` edits different files (`game_server_spot_test.cc`, `game_server_role_points_test.cc`, server BUILD). The two plans are disjoint and can run in either order.

## Out of scope / follow-ups

- **Test debt for the orchestrator to file as an issue (low):** `makeHost` in `src/unbound/server/game_host_test.cc:3146` builds every body with `makeAgent(x, y, 0, loadout.suit)`.
  - It drops the loadout's weapons, and it passes the spawn's y as `makeAgent`'s z parameter, so y is lost and the body floats at z = y.
  - Any test that checks a body's position in y or its weapons through it reads a test artefact.
  - Fix: a factory that keeps the loadout and places at (x, y), as this plan's test does. Re-run the file's 179 tests after the change.
- **The rest of the server rules pass:**
  - P-MOD-05 (score-limit end, capture "at once without re-touching");
  - P-MOD-76 (M-pick respawn drops the flag, event line, return timer);
  - P-MOD-79 (a stored setting applies on the next map);
  - P-MOD-81 (host or client as the named rabbit winner);
  - P-MOD-86 (roam re-seed of team flags).

## Open questions

None.

## Ready checklist (planner)

- [x] The test ran green, and the whole target stayed green (`probes/pa12-host-2`, BASE 41198d8); the sanity line passed.
- [x] Round 1's failure was traced to the test factory, not the product (game_host.cpp:333 passes `defaultLoadout(entrant_suit)`).
- [x] P-MOD-94's deletion is cited from `applyTeamRequest` and `assignTeam`; the coverage claims for P-MOD-64 are cited by test name and line.
- [x] The PLAYTEST rewrite is absolute; superseded steps are named.
- [x] Blast radius 0; 1 file.
