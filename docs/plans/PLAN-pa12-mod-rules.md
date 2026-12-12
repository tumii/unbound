# PLAN-pa12-mod-rules: flag drop on respawn, restart and stored settings, roam flags (P-MOD-05, -76, -79, -81, -86)

Status: ready
Pair: low (three tests added to three existing test files; the prober ran all three green and their targets stayed green; no product code)
Backlog source: `docs/plans/PLAN-RUNWAY-playtest-automation.md`, PA-12, MOD route (d), the server rules pass. Triage rows P-MOD-05, -76, -79, -81 and -86 are in `docs/reports/2026-12-11-playtest-triage-tables.md`.
Concept sources: none. The rules are the code's: `resolveFlagTouches`, `GameServer::resetAgent` and flag seeding, `HostCommands`, and the match verdict.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Five MOD steps check server rules by hand. Two of them are fully covered already. The other three each miss one case, and this plan adds those three tests. All five steps are then retired.

## Scope

- In:
  - `FlagRespawnDropSmokeTest.TheLeftFlagLiesDroppedWithItsReturnTimerAndADropEvent` (P-MOD-76);
  - `HostCommandsTest.RestartLeavesAStoredSettingUnapplied` (P-MOD-79);
  - `GameServerFlagPresenceTest.TdmToRoamSeedsTheNumberedFlagsAtHome` (P-MOD-86);
  - the PLAYTEST deletions.
- Out:
  - product changes;
  - the look of the event log, the banners and the summary (their layout tests exist; the pictures are route (b)).

## Current state (cited)

- **P-MOD-05, covered:**
  - a capture at the own home stand returns the carried flag and credits the capturer: `ResolveFlagTouchesTest.CaptureAtTheOwnHomeStandReturnsTheCarriedFlagAndCreditsTheCapturer` (physics/flag_step_test.cc:875);
  - no capture while the own flag is away: `CaptureIsRefusedWhileTheOwnFlagIsAway` (:911).
  - `resolveFlagTouches` (physics/flag_step.hpp:129–159) decides a capture from the touch on each tick, with no remembered touch. So the carrier standing on its stand captures on the tick its own flag is home again, without touching again.
  - The capture limit ends the match with a map summary: `GameServerMatchStatsTest.ACtfCaptureLimitGivesOneMapSummaryWithTheCaptureInTheRows` (server/game_server_test.cc:5267, `score_limit = 1`).
  - TDM has no flags: `SeededFlagsTest` / `FlagSeedForTest.FlaglessPlainModesSeedNone` (server/flag_presence_test.cc:206).
- **P-MOD-76, partly covered.**
  - The host's M-pick runs `GameHost::respawnLocal`, which ends in `GameServer::resetAgent` (server/game_host.cpp:1139). A joiner's request reaches the same call (:358).
  - `FlagRespawnDropSmokeTest.ARespawnedCarrierLeavesTheFlagWhereItsOldBodyStood` (server/flag_respawn_drop_smoke_test.cc) checks the flag's x/y, that it is not carried and that there is a `k_dropped` FlagEvent.
  - Not checked: the flag lands as `k_dropped` with its normal return timer and never goes home, and the match event `k_flag_dropped` the event log reads.
  - The event log turns that event into its line: `EventLogLineForTest.FlagDroppedOrThrownByDetailForEverySubject` (ui/event_log_test.cc:455).
- **P-MOD-79, covered except one clause:**
  - a stored value waits for the next map: `HostCommandsTest.SetRuleSettingStoresTheValueAndBroadcastsWithoutARebuild`, `ChangeMapWithoutModeAppliesTheStoredSettingOnlyOnceStored` (session/host_commands_test.cc:264, :286);
  - the mode vote queues its command: `GameHostVoteTest.PassedModeAndRestartVotesQueueTheirCommands` (server/game_host_commands_test.cc:1437);
  - `/list modes` names the running preset: `ModePresetCommandTest.ListModesNamesTheRunningPreset` (server/chat_rule_settings_test.cc:455);
  - a carrier kill under a flag-score preset: `StepMatchFlagScoreTest.ACarrierKillJumpingPastTheLimitEndsTheMatchNamingIt` (rules/match_test.cc:4491).

  Not covered: the step's over-correction, that `/restart` must not apply a stored value. `RestartCommand` is "rebuild; then restartReplayMap" (session/host_commands.hpp:98), with no rules change.
- **P-MOD-81, covered:**
  - the ego leading a teamless tally wins: `GameServerVerdictTest.TheEgoLeadingTheTallyAtATeamlessTimeLimitWinsOverAHigherTopScorer` (game_server_test.cc:7187);
  - MATCH WON for the winner and MATCH OVER for the rest, agent 0 included: `MatchBannerTest.*` (render/renderer_test.cc:535–623);
  - "<name> WINS" and the starred row, agent 0 included: `MatchSummaryLayoutTest.TeamlessWinnerFlagsThePlayer`, `AgentZeroAsWinnerNamesAndFlagsItsRow` (ui/match_summary_layout_test.cc:350, :388);
  - every joiner receives the summary: `GameHostTest.CtfCaptureSmokeEveryJoinerReceivesTheMapSummary` (game_host_test.cc:5322).
- **P-MOD-86, covered except the way back to roam:**
  - refusal of ctf on a one-flag map, privately and without a change: `HostFlagModeRefusalTest.*` (session/host_commands_test.cc:380–466), and the end-to-end `FlagModeGateSmoke.CtfIsRefusedThenAMapChangeHostsItThenDuelClearsTheFlags` (session/flag_mode_gate_smoke_test.cc:146);
  - every preset needs one flag: `FlagModeNeedTest.EveryPresetNeedsOneFlag`;
  - seeds per mode: `SeededFlagsTest.*` in server/flag_presence_test.cc;
  - transitions: `GameServerFlagPresenceTest.RoamToCtf…`, `CtfToRabbit…` and `TdmToDuel…`;
  - the tutorial flags: `FlagSeedingCatalogue.TheTutorialUnderFreePlaySeedsTheFlagsOfTeamsOneAndTwo`.

  Not covered: a change from a flagless mode back to roam brings the team flags back.

## Probe

Rounds `probes/pa12-rules-1` and `pa12-rules-2`, BASE f3cd9b5. The final, cumulative patch is `probes/pa12-rules-2/probe.patch`. No code fixes were needed. Round 1 added three includes to the smoke test: `<cstdio>`, `unbound/game/match_event.hpp`, `unbound/state/rules.hpp`.
- Round 1: the restart and roam tests passed (host_commands_test 69 of 69, game_server_flag_presence_test 11 of 11).
  - The flag test failed only on its phase expectation: one tick after the respawn the flag is `k_flying`. A released flag falls from carry height first.
  - The return timer was already set (60 s = `flag_return_ns`), and the `k_flag_dropped` event (subject carrier, flag team 2, detail 0) was present.
- Round 2: the flag test waits for the landing. The flag is `k_dropped` after 2 ticks, 0 mm off the old body in x and y, with the timer at 59.99 s of 60 s, and it was never `k_home`. All three targets passed.
- Sanity: `ARespawnedCarrierLeavesTheFlagWhereItsOldBodyStood`, `ChangeMapWithoutModeAppliesTheStoredSettingOnlyOnceStored` and `TdmToDuelTouchesNoFlag` passed.

## Design

### The three test files (the coder's, as the conversion itself)

Apply `probes/pa12-rules-2/probe.patch`. Then, in `src/unbound/server/flag_respawn_drop_smoke_test.cc`:
- remove the `std::printf("PROBE ...")` statement and its `#include <cstdio>`;
- remove the `int ticks` counter if only the print read it (keep the loop with a local counter);
- keep `match_event.hpp`, and keep `rules.hpp` only if the file still names something from it (the pre-commit tidy flags an unused include).

If `scripts/unused_deps.py --check` or the layering check asks for `//unbound/game:match_event` on `flag_respawn_drop_smoke_test`, add that dep. The probe built without it.

The tests, as a check list for the reviewer:
1. **`TheLeftFlagLiesDroppedWithItsReturnTimerAndADropEvent`** (flag_respawn_drop_smoke_test.cc):
   - Setup: the existing test's cavern. A team-1 carrier at x = −1000 mm holds team 2's flag and is respawned in place at x = −5000 mm.
   - On the respawn tick, `matchEvents()` holds `k_flag_dropped` with subject the carrier, `winner_team` 2 and detail 0.
   - The flag reaches `k_dropped` within 400 ticks (setup) without ever being `k_home`.
   - It lies within 1 mm of the old body's x and y.
   - Its `return_remaining_ns` is in (0, `rules.flag_return_ns`].
2. **`RestartLeavesAStoredSettingUnapplied`** (session/host_commands_test.cc, after `RestartRebuildsOnTheSameMapOnly`):
   - store `score_limit` = running + 5;
   - `RestartCommand` sets `world_rebuilt`;
   - `m_mode_rules` and `m_host.match().rules` equal the rules from before;
   - the overlay still holds the stored value.
3. **`TdmToRoamSeedsTheNumberedFlagsAtHome`** (server/game_server_flag_presence_test.cc, after `TdmToDuelTouchesNoFlag`):
   - on `allStandsMap()` under tdm there are no flags (setup);
   - after `setModeRules(roam)` the flags equal `seededFlags(map, roam)` by team, none is team 0, and all are `k_home`.

### Blast radius

- Three test sources (in `src/unbound/server` and `src/unbound/session`), possibly one test dep: 0 rdeps.
- 3 files (4 with BUILD), about 12 coder turns.

### Derived data

None.

## Acceptance criteria

1. The three tests exist as in `probes/pa12-rules-2/probe.patch`, without `PROBE` prints or `<cstdio>`. `//src/unbound/server:flag_respawn_drop_smoke_test`, `//src/unbound/session:host_commands_test` and `//src/unbound/server:game_server_flag_presence_test` pass.
2. The diff touches only those three test files and, if needed, the smoke test's BUILD deps.
3. `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

No new public API; the three tests are the deliverable, and the tester adds nothing.

Do not test:
- the 60 s return value;
- the tick count to landing;
- the stored value's number.

## Playtest steps

None added. At merge the orchestrator **deletes** P-MOD-05, P-MOD-76, P-MOD-79, P-MOD-81 and P-MOD-86, covered as listed in Current state and by the three new tests.

## Sequencing

1. The three tests in one step; it builds and passes on its own.
2. The PLAYTEST deletions (the orchestrator's, at merge).

Disjoint from `PLAN-pa12-mod-scoring` (spot and role-points test files) and `PLAN-pa12-mod-roster` (`game_host_test.cc`); any order.

## Out of scope / follow-ups

The remaining MOD route (d) passes:
- **tutorial:** P-MOD-10, -18, -39, -74, -75, -87;
- **loopback:** P-MOD-04, -09, -44, -60/-61, -97.

## Open questions

None.

## Ready checklist (planner)

- [x] All three tests ran green, and their targets stayed green (`probes/pa12-rules-2`, BASE f3cd9b5); sanity lines passed.
- [x] Round 1's phase failure was a wrong expectation in the test (a released flag falls first), settled by round 2; it is no product finding.
- [x] Every deleted step's coverage is cited by test name and file.
- [x] Superseded steps are named; no step is added.
- [x] Blast radius 0.
