# PLAN-pa12-mod-tutorial: tutorial steps to tests (P-MOD-10, -18, -39, -74, -75, -87)

Status: ready
Pair: low (five tests added to four existing test files; the prober ran all five green and their targets stayed green; no product code, no BUILD change)
Backlog source: `docs/plans/PLAN-RUNWAY-playtest-automation.md`, PA-12, MOD route (d), the tutorial pass. Triage rows P-MOD-10, -18, -39, -74, -75 and -87 are in `docs/reports/2026-12-11-playtest-triage-tables.md`.
Concept sources: none. The rules are the code's: `TutorialDirector`, the `k_steps` table, the shell's routing and cameras, and `applyZoom`.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Six tutorial steps check by hand what tests mostly cover already. This plan adds the five missing tests. It then retires five steps and cuts P-MOD-87 down to its one clause that only a human can see (the popups at 720p).

## Scope

- In:
  - `TutorialDirectorTest.ASlotSwitchRightAfterTheDiscGrantSticks` (P-MOD-10);
  - `TutorialDirectorArmoryTest.ASlotSwitchWhileStandingOnTheBoothThatEquippedSticks` (P-MOD-10);
  - `StepsTest.TheShieldedAndDiscRowsCallTheTargetABox` (P-MOD-75);
  - `CamerasTest.AnUnboundWheelNotchInTheSideViewGoesToTheRendererForTheSideView` (P-MOD-75, -87);
  - `ApplyZoomTest.AnAwayNotchZoomsInATowardNotchZoomsOutAndTheBoundsHold` (P-MOD-75, -87);
  - the PLAYTEST deletions and the one rewrite.
- Out:
  - product changes;
  - tutorial staging in `scene_viewer` (PA-6), which would retire P-MOD-87's 720p clause;
  - the look of the props and the beam (P-MOD-17's props bullet keeps the capsule-on-pad check).

## Current state (cited)

Test files are under `src/unbound/` unless a path starts with `unbound/`.

- **P-MOD-10:**
  - Switching right after a grant was not covered. A grant is an entry effect, applied once in `TutorialDirector::applyPhaseEntry` (tutorial/director.cpp:253). A booth applies from a queue filled when the ego enters it (`applyBooths`, :376). New tests 1 and 2.
  - Respawn after the hold: `TutorialDirectorTest.DeathRespawnsInTheStartSpawnZoneAfterTheConfiguredDelay` (tutorial/director_test.cc:703). The front end builds the director with `k_tutorial_spawn_hold_s` (app/tutorial_front.cpp:19).
  - No kill-cam: local play has no kill-cam path. `runPhysicsThread` (session/local_session.hpp:120) takes no `kill_cam` and no kill-cam request buffer; only the host and client threads do (app/main.cpp:1217, :1230).
  - Keep-first on over-capacity: `SanitizeLoadoutTest.ExceedingCapacityClearsTheLaterPositionNotTheEarlierOne` (unbound/game/loadout_test.cc:355). A bot match sanitizes through `GameHostTest.InvalidLoadoutSpawnsSanitizedInstead` (server/game_host_test.cc:2394). Config loadouts sanitize through `LoadoutFromConfigTest.*` (app/loadout_config_test.cc).
- **P-MOD-18, covered:**
  - clusters: `HoverCycleTest.TheHeavyFromRestClimbsHoversFallsRestsAndRepeats` and `PairCycleTest.TheMediumsFlyOneAtATimeAlternatingWithoutLandingDamage` (tutorial/bots_test.cc:645, :749);
  - ring dashes: `RingInputsTest.NoTwoConsecutiveDashesShareADasherOrADirection` and `EveryDirectionOccurs` (:597, :605);
  - respawn at the anchor in spawn hold, and the sixth kill completing the step: `TutorialDirectorBotsTest.AKilledBotIsBackAtItsAnchorAfterTheDelayInSpawnHold` and `KillingFiveBotsLeavesTheStepAndTheSixthCompletesIt` (director_test.cc:2365, :2350);
  - a pushed-off medium walks home: `PairCycleTest.APushedOffMediumIsBackHomeBeforeItFliesAgain` (bots_test.cc:759);
  - the turret: `AProtectorRequestWhileTheHeavyRestsIsPlacedPromptly` places a CORE turret, and `AProtectorRequestMidFlightIsPlacedAfterTheFlight` places it only after landing (director_test.cc:2429, :2457). The protector targets hostile rounds, not agents (`stepProtector`, physics/deployable_step.hpp:220–237), so "shoots at you" means it shoots the player's discs: `StepProtectorTest.HostileDiscWithinRangeFiresAChaingunRound` (physics/deployable_step_test.cc:1296);
  - the bots never attack: `HoverInputTest.NeverAttacksInAnyStage`, `PairInputsTest.NeverAttacksOrThrows` and the smoke `SmokeIdleEgoBotsNeverAttackStayNearHomeThenDieOnceEachToFinish`.
  - The collision-kill line ("kept for v0") is a note, not a check.
- **P-MOD-39, covered:**
  - The jump row reads "Jump with {up}." and the ski row "Hold {down} …" (tutorial/steps.hpp:319, :335).
  - `{up}` is the jump binding and `{down}` the ski binding: `TutorialKeyNamesTest.UpPrefersJumpDownPrefersSkiSameAsHudKeyLabels` (shell/hud_weapon_keys_test.cc:356).
  - The substitution itself: `SubstituteKeyNamesTest.*` (ui/tutorial_view_test.cc).
  - The default key names are KEYS.md's defaults, not a test value.
  - SKI lights from `ski_held` (shell/hud_state.cpp:93), and the lit state follows the levels: `KeymapCapsTest.SliceSetLitFollowsLevelsFieldByField` (render/keycaps_test.cc:114).
  - Leg A's wall locks a rider of every suit: `TutorialMapPhysicsTest.TheLegAWallLocksARiderOfEverySuit*` and `EverySuitRidingLegAsWallLowThenHoldingBackLandsOnA` (tutorial/map_test.cc:1041–1136).
- **P-MOD-74, covered:**
  - In the tutorial, every command alternative is refused with only "not in the tutorial": `TutorialCommandReplyTest.*` (session/local_commands_test.cc:739–790). Replies without a command (`/help`, `/list maps`) come back unchanged (:765).
  - The wrapper runs only while `tutorial.director != nullptr` (session/local_session.cpp:506), so play outside the tutorial is untouched.
  - F5 does nothing in the tutorial: `RoutingTest.FlyDoesNotToggleDebugSpectateInTheTutorial` (shell/routing_test.cc:566). It works outside: the toggle tests at :559–563.
- **P-MOD-75:**
  - The mouse wheel is named only on the move-right row, not the bowl: `StepsTest.OnlyTheMoveRightRowMentionsTheMouseWheel` (tutorial/steps_test.cc:233). This supersedes the step's bowl clause.
  - The revolver: `TheFireAndShieldedRowsNameTheRevolver` (:226). The "box" wording was not covered: new test 3.
  - The 2D wheel zoom was not covered: a wheel notch reaches `RendererWheel` (shell/cameras.cpp:115–121), then `Renderer::onMouseWheel`, which calls `applyZoom` in 2D (render/renderer2d_impl.cpp:171). No test covered either link: new tests 4 and 5.
  - TARGETING LASER:
    - it follows BOOM BLASTER and names the laser key: `TutorialDirectorPopupTest.TheTargetingLaserFollowsBoomBlasterAndNamesTheLaserKey` (director_test.cc:3651);
    - it is raised once per run: `TheBoomBlasterBoothQueuesItsPopupOnce` (:3314);
    - a second large booth raises nothing: `ASecondLargeBoothRaisesNoNewPopup` (:3666);
    - a large booth refused as light raises nothing: `ALargeBoothAsLightIsRefusedAndRaisesNoTargetingLaser` (:3687);
    - dismissing works only after the minimum open time: `TutorialShellPopupTest.ADismissBeforeTheMinimumOpenTimeIsIgnored` (tutorial/shell_state_test.cc:206).
  - The laser on the mortar and its toggle: `LaserWantedTest.OnTheLargeCarrierItWaitsForTheDrawAndTheLatch` (physics/weapon_warmup_test.cc:250) and `ControlsTest.LargeCarrierLaserPassesTheRawLevelInToggleMode` (shell/controls_test.cc:250).
  - Suit capsules on their pads: `TutorialDirectorArmoryTest.SuitPropsCentreAtHalfTheSuitHeightAboveTheFloor` (:3774). The look stays in P-MOD-17's props bullet.
  - Flags hidden before the grab step:
    - in the director view, `TutorialDirectorFinaleTest.FlagMarkersShowFromTheGrabStepAndOnceCompleted` (:2803);
    - in the 3D markers and in the minimap and map-screen overview, frame_assembly_test.cc:889–933.
  - An early grab completes the grab step at once: `AFlagGrabbedDuringTheVolcanoStepCompletesTheGrabStepAtOnce` (:3752).
- **P-MOD-87:**
  - (1) The name step posts no chat line, and the greeting is followed by the move-left message: `TheNameStepPostsNoChatLine` (:677), `TutorialDirectorLinesTest.TheGreetingIsFollowedByTheMoveLeftMessage` (:3826).
  - (2) The wheel is mentioned only on the move-right row (above), and the 2D zoom is new tests 4 and 5.
  - (3) and (4) Each popup is raised once, keeps its title, and has no raw braces, with the map and loadout key names substituted: `EnteringTheMapRaisesTheMapScreenPopupOnce` and `EnteringTheLoadoutRaisesTheLoadoutScreenPopupOnce` (:3908, :3912, through `expectScreenPopup`). The minimum open time is tested in shell_state_test.cc:206. M opens the map with `tutorial_map_screen` (routing_test.cc:741), and that gate opens at the map step (`TheMapScreenGateOpensFromTheMapStepOn`, :1944).
  - The over-correction (other tutor lines go missing): `EveryPhaseAfterTheNameDrainsItsOwnMessageOnce` (:3834).
  - Not covered: (5) the popups reading fully at 720p. That needs tutorial staging in the scene viewer (PA-6).

## Probe

Round `probes/pa12-tut-1`, BASE 8afffdf. The patch is `probes/pa12-tut-1/probe.patch`.
- The only fixes were `#include <cstdio>` in director_test.cc and renderer_test.cc, for the probe prints.
- All five tests passed. The targets passed in full: director_test 161, steps_test 29, cameras_test 82, renderer_test 64.
- Readings:
  - disc grant: the switch to slot 1 held over 120 ticks, still in k_disc;
  - booth: the ego switched from the pistol to slot 2 (the disc) and stayed on it;
  - zoom: one away notch raised `pixels_per_mm` (0.0375 to 0.043125).
- Sanity: `TheDiscLauncherIsInSlotTwoAndCurrentOnKDiscEntry`, `ThePistolBoothEquipsThePistolInSlotOneAndCompletesTheBooths`, `DebugSpectateFreeFlyTakesAWheelNotch` and `TheFireAndShieldedRowsNameTheRevolver` passed.

## Design

### The four test files (the coder's, as the conversion itself)

Apply `probes/pa12-tut-1/probe.patch`. Then:
- remove every `std::printf("PROBE ...")` statement;
- remove the `#include <cstdio>` the probe added to `src/unbound/tutorial/director_test.cc` and `src/unbound/render/renderer_test.cc`, unless the file still uses it elsewhere;
- remove the locals that only the prints read.

Placement: the two director tests go at the end of director_test.cc, the steps test after `TheFireAndShieldedRowsNameTheRevolver`, the cameras test after `DebugSpectateFreeFlyTakesAWheelNotch`, and the zoom test at the end of renderer_test.cc's anonymous namespace.

The tests, as a check list for the reviewer:
1. **`ASlotSwitchRightAfterTheDiscGrantSticks`** (tutorial/director_test.cc):
   - at k_disc entry the disc is current in slot 2 and slot 1 is occupied (premises);
   - one tick with `intents.select_slot = 1`, then 120 idle ticks;
   - slot 1 is current and the phase is still k_disc.
2. **`ASlotSwitchWhileStandingOnTheBoothThatEquippedSticks`** (tutorial/director_test.cc):
   - after the pistol booth, slot 1 is current (premise);
   - the first occupied slot of weapon 2..4 is selected while the ego stays on the booth, then 120 ticks run;
   - that slot is current and still holds its weapon.
3. **`TheShieldedAndDiscRowsCallTheTargetABox`** (tutorial/steps_test.cc): the k_shielded and k_disc rows' messages mention "box".
4. **`AnUnboundWheelNotchInTheSideViewGoesToTheRendererForTheSideView`** (shell/cameras_test.cc):
   - in the initial side view, with and without a mouselook backend, a `Wheel{±1}` notch yields `renderer_wheel` with the same notches and `ViewMode::k_side`;
   - no FOV step.
5. **`AnAwayNotchZoomsInATowardNotchZoomsOutAndTheBoundsHold`** (render/renderer_test.cc):
   - `applyZoom` with +1 raises `pixels_per_mm` and −1 lowers it;
   - 200 notches either way end exactly at `k_max_pixels_per_mm` or at the given minimum.

### Blast radius

- Four test sources (`src/unbound/tutorial`, `src/unbound/shell`, `src/unbound/render`): 0 rdeps, no BUILD change.
- 4 files, about 12 coder turns.

### Derived data

None.

## Acceptance criteria

1. The five tests exist as in `probes/pa12-tut-1/probe.patch`, with no `PROBE` prints. `//src/unbound/tutorial:director_test`, `//src/unbound/tutorial:steps_test`, `//src/unbound/shell:cameras_test` and `//src/unbound/render:renderer_test` pass.
2. The diff touches only those four test files.
3. `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

No new public API. The five tests are the deliverable, and the tester adds nothing.

Do not test:
- the 1 s spawn hold value;
- the zoom step factor;
- the default key names.

## Playtest steps

None added. At merge the orchestrator:
- **deletes** P-MOD-10, P-MOD-18, P-MOD-39, P-MOD-74 and P-MOD-75, covered as listed in Current state and by the five new tests;
- **rewrites** P-MOD-87 to its fifth clause alone: "P-MOD-87 Tutorial screen popups at 720p (`./play --tutorial` from a fresh start, 1280x720): the MAP SCREEN popup after leg E and the LOADOUT SCREEN popup after the sixth target bot each read fully, unclipped. Unphotographed (the scene viewer cannot show a tutorial phase)."

## Sequencing

1. The five tests in one step; it builds and passes on its own.
2. The PLAYTEST deletions and the rewrite (the orchestrator's, at merge).

Disjoint from `PLAN-pa12-mod-rules` (flag smoke, host commands and flag presence test files); any order.

## Out of scope / follow-ups

- The MOD loopback pass: P-MOD-04, -09, -44, -60/-61, -97.
- PA-6 tutorial-phase staging, which would retire the rewritten P-MOD-87.

## Open questions

None.

## Ready checklist (planner)

- [x] All five tests ran green, and their targets stayed green (`probes/pa12-tut-1`, BASE 8afffdf); the sanity lines passed.
- [x] Every deleted clause's coverage is cited by test name and file. The bowl wheel clause of P-MOD-75 is superseded by the move-right row. "Shoots at you" in P-MOD-18 reads as "shoots your rounds", per `stepProtector`.
- [x] Superseded steps are named, one step is rewritten, and no step is added.
- [x] Blast radius 0.
