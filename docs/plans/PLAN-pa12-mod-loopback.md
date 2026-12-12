# PLAN-pa12-mod-loopback: slice wars, roster, internal maps, shootout, no-slice host (P-MOD-04, -09, -44, -60, -61, -97)

Status: ready
Pair: low (two tests added to two existing test files plus one BUILD `data` entry; the prober ran both green and their targets stayed green; no product code)
Backlog source: `docs/plans/PLAN-RUNWAY-playtest-automation.md`, PA-12, MOD route (d), the loopback pass. Triage rows P-MOD-04, -09, -44, -60, -61 and -97 are in `docs/reports/2026-12-11-playtest-triage-tables.md`.
Concept sources: none. The rules are the code's: slice wars (`rules/slice_wars.hpp`, `stepMatch`), shootout (`rules/shootout.hpp`), `executeHostCommand`, `mapFilePath`, and `server_clamp`.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

These six MOD steps were triaged for a loopback harness. Each has rule-level and host-level tests that cover it clause by clause, except two gaps: the bot roster's suit and team through rebuilds, and an internal map reached through `map_path`. This plan adds those two tests. It then retires five steps and cuts P-MOD-97 down to the one clause that sits in `main.cpp` (PA-8's route).

## Scope

- In:
  - `HostCommandsTest.SpawnedHeaviesOnTeamTwoKeepSuitAndTeamThroughRestartMapAndModeChanges` (P-MOD-09);
  - `MapPathResolutionSmokeTest.AnInternalStemLoadsThroughTheSamePath` (P-MOD-44), with `//maps:ubdev_rolling_hills` added to that target's `data`;
  - the PLAYTEST deletions and the one rewrite.
- Out:
  - product changes;
  - the process-level checks (exit code and stdout of a refused start, the host's window backend), which are PA-8's two-process smoke;
  - banner and HUD looks (route (b)).

## Current state (cited)

Paths are under `src/unbound/` unless they start with `unbound/`.

- **P-MOD-04, covered:**
  - A round in which team 1 kills team 2 moves the front toward team 2. Both duelists lose their bodies, the flags go home, deployables are cleared, and the next live round adds the defender's protector on team 2. A kill in the last slice restarts that slice with a fresh protector. All of this is in `GameServerTest.SliceWarsRoundHooksMoveTheFrontAndRebuildTheProtectorEachRound` (server/game_server_test.cc:3828).
  - Rule-level coverage of the same: `StepMatchTest.AWonSliceWarsRoundMovesTheFrontAndTheNextRoundAddsTheDefendersProtector` (rules/match_test.cc:1894) and `SliceWarsTest.FrontAfterRoundStepsTowardTheWinnersEnemyAndClampsAtTheEdges` (rules/slice_wars_test.cc:46).
  - Only the front can be picked: `SliceWarsTest.ZoneOwnersOpenOnlyTheFrontAndCloseEveryOtherSlice` (:68), and `GameServerSetZoneOwnersTest.AClosedZoneRefusesPicksInItsLinkedSpawnZone` (game_server_test.cc:5157).
  - A draw leaves the front unchanged: `SliceWarsDrawFromATimedOutRoundLeavesTheFrontUnchanged` (:3965).
  - The protector defends the end team and faces the attacker: `SliceWarsTest.ProtectorAtTheFirstSlice…`, `ProtectorAtTheLastSliceDefendsTeamTwo` (slice_wars_test.cc:256, :278). It shoots hostile rounds only: `StepProtectorTest.HostileDiscWithinRangeFiresAChaingunRound` (physics/deployable_step_test.cc:1296).
  - Capture:
    - it counts only inside the holder's own open zone: `SliceWarsTest.Capturer*` (slice_wars_test.cc:139–236), including the wrong zone, a closed zone and a dropped flag;
    - it ends the match and the intermission resets the front: `SliceWarsCaptureEndsTheMatchAndTheFollowingIntermissionResetsTheFront` (game_server_test.cc:3894);
    - the ladder rotates: `StepMatchTest.ASliceWarsResetRemovesTheDuelistsInLadderOrder` (match_test.cc:1829);
    - a carried flag goes home at round end: `SliceWarsRoundEndReseedsACarriedFlagAtHome` (game_server_test.cc:3989).
  - A carrier's death drops the flag, and a defender's touch returns it: the general flag rules in physics/flag_step_test.cc (`ResolveFlagTouchesTest.*`).
  - Refusals and duel on the map:
    - the testbed fails the layout rule: `MapHostsSliceWarsTest.AMapFailingTheLayoutRuleDoesNot` (session/command_rules_test.cc:236);
    - `hostedMapRefusal` (app/main.cpp:388) prints that rule's error;
    - duel on slice_valley restores the authored owners and switches the hooks off: `SwitchingAwayFromSliceWarsRestoresTheAuthoredOwnersAndDisablesTheHooks` (:4043);
    - no front label without owners: `MatchHudViewFrontTest.SliceWarsWithEmptyOwnersHasNoLabel` (app/match_hud_view_test.cc:242).
  - The step's last bullet ("With team 2's flag taken …") is a CTF clause, covered by `ResolveFlagTouchesTest.CaptureIsRefusedWhileTheOwnFlagIsAway` (physics/flag_step_test.cc:911).
- **P-MOD-09:**
  - Kept from the triage: one body per roster entry after each rebuild. These tests cover it: `HostCommandsTest.RestartRebuildsOnTheSameMapOnly` and `ChangeMapWithoutModeRebuildsOnTheLoadedMap` (session/host_commands_test.cc:496, :202), and `SetModeKeepsEveryBotsRequestedTeam` (:551).
  - Not covered: the suit, and the team of the bodies, through restart, map and mode changes. New test 1.
  - Local play: `LocalCommandsTest.KickOfARosterBotRemovesItsEntryAndBody`, `SpawnBotsWithRoomAppendsEveryBotWithABody` and `RestartOnlyRebuilds` (session/local_commands_test.cc:422, :379, :346).
  - The step's player-first syntax and the "F2 rejoins" clause are obsolete (triage).
- **P-MOD-44:**
  - `/list maps`, the force refusal and `/dev_test_map` are covered (server/chat_commands_test.cc:1535–1590).
  - Not covered: a session start on an internal map through `map_path`. The start reads `mapFilePath(config.map_path)` through `resolveRuntimePath` (app/main.cpp:1210, and the smoke test's own path, app/map_path_resolution_smoke_test.cc:23). New test 2.
  - `game_mode = tdm` needs no flags: `FlagModeNeedTest.PlainModesNeedTwoFlagsForCtfAndSliceWarsAndNoneOtherwise` (server/flag_presence_test.cc:151).
- **P-MOD-60, covered:**
  - Going live leaves bodies on the two fighters only: `GameServerShootoutTest.GoingLiveLeavesBodiesOnTheTwoFightersOnly` (game_server_test.cc:6176).
  - A replacement leaves the survivor's armor and position alone, and every round starts fresh: `GameHostShootoutTest.FightersStandFreshAtEachRoundAndAReplacementLeavesTheSurvivorAlone` (server/game_host_test.cc:7359).
  - The replacement spawns on its own last-requested spot when its `k_up_next` fires (game_host_test.cc:4246). "YOU ARE UP NEXT" is the viewer's `k_up_next` banner (render/visuals.hpp:715; render/renderer_test.cc).
  - A dead fighter stays out of the round: `ShootoutStepTest.AFighterDeathEliminatesItAndCallsTheNextTeammate` (rules/match_test.cc:3727) and `InLiveOnlyAFighterIsRespawned` (:6242).
  - The round ends only with the last fighter: `TheLastFighterDeathEndsTheRoundForTheOtherTeam` (match_test.cc:3752).
  - The bout clock: `ShootoutBoutClockTest.PhaseEndsAtTheBoutEndThenZeroWhileDraining` (:4082).
  - A mid-round joiner gets no body: `AJoinersFirstSpawnInLiveGetsAnIdButNoBody` (game_host_test.cc:7460).
  - The "Not yet expected" line is a note.
- **P-MOD-61, covered:**
  - The drain:
    - no drain while the clock runs: `ShootoutBoutClockTest.NoDrainWhileTheBoutClockRuns` (match_test.cc:4002);
    - armor drains and the shield is kept: `PastTheBoutClockFightersLoseArmorByTheDrainStepsAndKeepTheirShield` (game_server_test.cc:6184);
    - every suit's full armor drains in the same time: `ShootoutDrainStepTest.DrainsEachSuitsFullArmorInOneHundredOverKSeconds` (rules/shootout_test.cc:153);
    - a fighter drained out dies by its own hand: `AFighterDrainedFromOneArmorDiesByItsOwnHand` (:6225);
    - a fighter change restarts the clock: `AFighterChangeRestartsTheClock` (match_test.cc:4044);
    - the survivor is untouched (7359 above).
  - The intermission:
    - no drain: `NoDrainInTheIntermission` (:4058);
    - no bodies: `InTheIntermissionAWaitingMemberGetsNoBody`, `…TheLosingTeamsLastFighterGetsNoBody`, `…AfterADrawNobodyGetsABody` (game_server_test.cc:6256–6308);
    - the next round starts fresh (7359).
  - Spectating in warmup: `AFrontEntrantsSpectateRequestIsAPlainSpectate` (game_host_test.cc:7531), and `JoinFlowTest.NobodyIsADuelistInShootoutAndTheButtonSpectates` (ui/join_flow_test.cc:487).
- **P-MOD-97, covered except the host's backend:**
  - A no-slice session is unclamped: `freeHeading()` unless the clamp is `y0` (app/main.cpp:771).
  - Joiners learn that the slice view is forbidden: `GameHostTest.AnnouncesTheSessionClampToJoiners` and `ClampedSessionAnnouncesSliceViewAllowedUntilUnclamped` (game_host_test.cc:1383, :1560).
  - The toggle is refused and mouselook forced for a networked, unclamped no-slice session: `ViewPolicyTest.*` (shell/view_policy_test.cc:12–39). The host gets the same flag (app/main.cpp:846, :1212).
  - The refusal without a 3D backend: `ServerClampTest.ListenHostRefusesNoSliceOnlyWithoutA3dBackend` (config/server_clamp_test.cc:18).
  - Not covered by a test: `render3d = true` for a no-slice host, inline in `main` (app/main.cpp:667–676). That is PA-8's route.

## Probe

Round `probes/pa12-loop-1`, BASE 70e0bfb. The patch is `probes/pa12-loop-1/probe.patch`.
- The only fixes were `#include <cstdio>` for the probe prints.
- Both tests passed. host_commands_test passed 70 of 70, and map_path_resolution_smoke_test 3 of 3.
- Readings:
  - three heavies on team 2 after the spawn, the restart and the map change;
  - roam rebuilds the world with the three heavies on team 0, the teamless mode's resolved team;
  - tdm rebuilds them on team 2;
  - `ubdev_rolling_hills` resolves to the runfile `maps/ubdev_rolling_hills.map.ubd` and loads.
- Sanity: `RestartRebuildsOnTheSameMapOnly`, `ChangeMapWithoutModeRebuildsOnTheLoadedMap` and `TheDefaultSavedSetsMapPathLoads` passed.

## Design

### The two test files and the BUILD entry (the coder's, as the conversion itself)

Apply `probes/pa12-loop-1/probe.patch`. Then:
- remove every `std::printf("PROBE ...")` statement;
- remove the `HostCommandOutcome const roam`/`tdm` locals that only the prints read. Keep the two `SetModeCommand` runs, as `EXPECT_TRUE(run(...).world_rebuilt)`;
- remove the probe's `#include <cstdio>` unless the file uses it elsewhere.

Keep the BUILD `data` entry `//maps:ubdev_rolling_hills` on `//src/unbound/app:map_path_resolution_smoke_test`.

The tests, as a check list for the reviewer:
1. **`SpawnedHeaviesOnTeamTwoKeepSuitAndTeamThroughRestartMapAndModeChanges`** (session/host_commands_test.cc, after `SetModeKeepsEveryBotsRequestedTeam`):
   - `SpawnBotsCommand{team 2, count 3, heavy}` gives three roster entries (premise);
   - after the spawn, `RestartCommand`, `ChangeMapCommand{k_catalogue_stem}`, `SetModeCommand{roam}` and `SetModeCommand{tdm}`, each rebuild gives one body per entry;
   - every entry stays team 2 and heavy, and every body is heavy;
   - the bodies are on team 2 everywhere except under roam.
2. **`AnInternalStemLoadsThroughTheSamePath`** (app/map_path_resolution_smoke_test.cc): `loadMap(resolveRuntimePath(mapFilePath("ubdev_rolling_hills")))` does not throw.

### Blast radius

- Two test sources and one test target's `data`: 0 rdeps.
- 3 files, about 10 coder turns.

### Derived data

None.

## Acceptance criteria

1. Both tests exist as in `probes/pa12-loop-1/probe.patch`, with no `PROBE` prints. `//src/unbound/session:host_commands_test` and `//src/unbound/app:map_path_resolution_smoke_test` pass.
2. The diff touches only those two test files and `src/unbound/app/BUILD.bazel` (one `data` entry).
3. `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

No new public API. The two tests are the deliverable, and the tester adds nothing.

Do not test:
- the bot ids;
- the team a teamless mode resolves to;
- the map file's location.

## Playtest steps

None added. At merge the orchestrator:
- **deletes** P-MOD-04, P-MOD-09, P-MOD-44, P-MOD-60 and P-MOD-61, covered as listed in Current state and by the two new tests;
- **rewrites** P-MOD-97 to "P-MOD-97 A no_slice host starts in 3D (`server_clamp = no_slice`, `render_mode = 2d`, `./play --host`): the host window opens in the 3D backend in a mouselook view. Wrong: the host starts in 2D. Unphotographed." PA-8's two-process smoke is its later route.

## Sequencing

1. The two tests and the BUILD entry in one step; it builds and passes on its own.
2. The PLAYTEST deletions and the rewrite (the orchestrator's, at merge).

Shares `session/host_commands_test.cc` with `PLAN-pa12-mod-rules` (already merged: `RestartLeavesAStoredSettingUnapplied` is on main). It is disjoint from `PLAN-pa12-mod-tutorial`; any order.

## Out of scope / follow-ups

- PA-8: the two-process smoke. It would retire the rewritten P-MOD-97 and check the refused-start exit codes (`hostedMapRefusal`, the no-slice refusal) end to end.
- Small, optional: moving the no-slice host's backend choice out of `main` into a pure leaf next to `listenHostAllowed` would make it unit-testable. That is a product change, not part of this conversion.

## Open questions

None.

## Ready checklist (planner)

- [x] Both tests ran green, and their targets stayed green (`probes/pa12-loop-1`, BASE 70e0bfb); the sanity lines passed.
- [x] Every deleted clause's coverage is cited by test name and file; obsolete clauses are named.
- [x] Superseded steps are named, one step is rewritten, and no step is added.
- [x] Blast radius 0.
