# Test-suite audit

Scope: every GoogleTest and Python unit test file in the repository, plus the tests named "smoke".
Method: 38 groups of test files. In each group a reviewer lists prune candidates, then a skeptical second reviewer re-reads each candidate and either confirms it, refines the action, or rejects it. Editors apply the confirmed delete / merge / convert actions on a branch. Anything that needs a header change, a policy decision or a file outside an editor's list is reported instead.

## 1. Summary

| | Count |
|---|---|
| Test files audited | 961 |
| Tests audited | 23,033 |
| Candidates raised | 610 (257 high, 281 medium, 72 low confidence) |
| Rejected by the second reviewer | 84 |
| Survived verification | 526 findings, covering 846 test names |
| Survivors by refined action | delete 338, merge 117, convert_to_behaviour 39, report_only 23, move 9 |
| Edit entries applied | 371 (delete 219, merge 102, convert 38, mixed 12) |
| Test names touched by the edits | about 750 (deleted 427, merged away 212, converted 63, mixed about 48) |
| Edit entries skipped | 12 (4 already done, 3 kept on review, 5 need a cross-file edit) |
| BUILD edits | 11 (2 `cc_test` targets removed, unused deps dropped; `//:smoke` untouched) |
| Net diff | 244 files, +1,293 / -8,337 lines |
| Net tests removed | about 670: `TEST*(` -730 / +71, Python `def test_` -14 / +1 (about 2.9 % of the suite) |

The second reviewer's rejections track confidence: 252 of 257 high-confidence candidates survive, but only 35 of 72 low-confidence ones.
Rejections by category: duplicate 39, trivial 14, value pin 10, tautology 9, slow 4, other 8.
The usual reason is a claimed coverer that does not cover all of it: a different yaw, a field the coverer never sets, or a header promise ("Pure") that only this test checks.

### Verdict on the suspicion

The suspicion holds in kind but not in scale.
The suite does only grow: when a test is superseded by a later sweep or a broader suite, nobody deletes the earlier one. 69 % of the surviving findings are duplicates of this kind (363 of 526).
Value pins are rarer than feared (56 survivors). Most tests check relations, invariants and documented contracts, and the "tests enforce behaviour" rule is mostly followed.
The padding is real but thin: about 3.7 % of tests are flagged, and 2.9 % are removed. This is not a rewrite.

Surviving findings per 1,000 tests, by module (modules with at least 150 tests):

| Worst | per 1k | Cleanest | per 1k |
|---|---|---|---|
| `src/unbound/config` | 113 | `src/unbound/replay` | 3 |
| `unbound/game` | 102 | `src/unbound/shell` | 7 |
| `unbound/common` | 86 | `maps/tools` | 9 |
| `unbound/modelling/suit` | 77 | `src/unbound/tutorial` | 16 |
| `src/unbound/app` | 62 | `src/unbound/audio` | 17 |
| `src/unbound/ui` | 54 | `src/unbound/session` | 18 |
| `unbound/kinematics` | 50 | `src/unbound/rules` | 20 |

`unbound/modelling/weapon` is below the size cut, but its group (with `unbound/profile`, 188 tests) has the highest rate of all: 128 per 1,000.
In absolute terms, physics (128 test names) and render (132) carry the most findings because they hold the most tests (2,924 and 3,787). Their rate is middling: 44 and 35 per 1,000.
The worst modules share one shape: a data table (weapons, suits, config keys, loadouts) with tests that were added per row and per plan.

## 2. Findings by category

Counts are survivors / raised.

### Duplicates (363 / 402)

229 duplicates sit in the same file as their coverer and 134 in another file, mostly in the same package.

- `src/unbound/physics/physics_world_test.cc:ApplyDamageTest.FullyAbsorbedByShieldWhenWithinRemainingShield`, plus four siblings. These are single-suit versions of the per-suit `ApplyDamageReductionTest` block in the same file. Deleted.
- `src/unbound/physics/projectile_test.cc:StepProjectileTest.PreservesIdAcrossTicks` / `PreservesOwnerAcrossTicks` / `PreservesOwnerTeamAcrossTicks`. `projectile_origin_test.cc:ProjectileOriginTest.StepProjectileLeavesTheWholeSpawnUnchangedOverOneAndTenTicks` checks the whole spawn. Deleted.
- `src/unbound/animation/body_motion_drive_test.cc:ApplyLookPoseTest.WithoutARootPitchTheLookFieldsAreLookPosesExactly` checks two of four fields. `ApplyLookPoseNeckHipTest.WithoutARootPitchAllFourLookFieldsAreLookPosesExactly` runs the same sweep on all four. Deleted. This is the "NeckHip" layer: a later suite restates the earlier one with more fields.
- `src/unbound/sync/serialization_test.cc:SerializationTest.WeaponByteAcceptsShockBaton`, `LoadoutWithShurikenLauncherLRoundTrips` and three more. There is one round-trip test per weapon. They are merged into `EveryWeaponByteRoundTripsInEveryLoadoutSlot`, which loops over `weapon::k_weapons`.
- `unbound/modelling/suit/skeleton_test.cc:BodyPartBonesTest.EveryJointSphereSitsOnItsBonesJoint` has the same name and assertion as `body_test.cc:BodyTest.EveryJointSphereSitsOnItsBonesJoint`, which covers more parts. Deleted.
- `src/unbound/config/game_config_test.cc:GameConfigTest.BodyMotionDefaultsToTrueAndParsesFalse` and per-key siblings are covered by the parameterised `BoolKeyTest/SixKeys.*`, which came later. Deleted.

### Value pins (56 / 66)

- `src/unbound/physics/suit_test.cc:StictionConstantsTest.MatchOriginalEgoConstantsExactly` asserts `k_stiction_speed == 3000` and `k_stiction_max_decel == 20000`. Deleted.
- `unbound/game/loadout_test.cc:SlotSwitchDurationTest.TheRobotArmDrawTakesFourHundredMilliseconds` compares a constant with its own literal. Deleted.
- `src/unbound/config/game_config_test.cc:GameConfigTest.FlagReturnSDefaultsToSixty` becomes `FlagReturnSDefaultMatchesEveryModePreset`, which is the header's actual promise.
- `src/unbound/physics/collision_test.cc:ChooseSweepSubstepCountTest.ClampsToASaneUpperBound` no longer checks `== 64`. It now checks that the count saturates and stays at or above an ordinary displacement's count.
- `src/unbound/ui/funnel_panels_test.cc:FunnelPanelsTest.PanelAlphaIsSixtyPercentForDoneAndTwentyForLocked` pins 1.0/0.6/0.2. Deleted; `PanelAlphaDoneOutranksLocked` keeps the ordering.

Related pins on literal angles around a named constant now derive from it: thruster cone 19/21 deg, outline crease 14/16 deg. The same goes for counts that come from a table row: boom blaster pellets 7, HUD dictionary 33/24.

### Tautologies (53 / 62)

These assertions cannot fail.

- `src/unbound/render/visuals_test.cc:TrailWindowNsForProjectileTest.ShurikenWindowMatchesTheDiscsOwnWindow` compares `trailWindowNsForProjectile(k_disc)` with itself.
- `src/unbound/app/build_stamp_test.cc:BuildStampTest.CommitIsConstantForTheProcess` is `buildCommit() == buildCommit()` on a link-stamped constant.
- `maps/ubd_tutorial_source/gen_tutorial_test.py:TutorialOutputTest.test_tube_is_twice_the_light_apex_plus_suit_and_margin_over_the_pillar_top` re-evaluates the generator's own formula from the same constants.
- `unbound/modelling/weapon/weapon_geometry_test.cc:WeaponPartsTest.EveryHalfLimbFoldsBackWithinTheSpinesLength` and two siblings repeat header `static_assert`s one to one. About 25 runtime tests across modelling, physics and render restate a `static_assert`.

### Trivial and measurement-only (34 / 48)

- `src/unbound/physics/physics_world_test.cc:StepTest.JumpRateLimitStandingHangTimeMeasurement` prints to `std::cerr` and asserts only setup. Deleted.
- `src/unbound/render/suit_mesh_test.cc:FacetedPlatesTest.TheTorsoPiecesRestGapsArePrinted` has no assertion. Deleted.
- `src/unbound/physics/ballistic_aim_test.cc:BallisticLaunchDirectionTest.EqualInputsGiveEqualOutputs` calls a pure function twice in one process. Deleted.
- `src/unbound/shell/hud_state_test.cc:BuildHudStateTest.ModalOpenFalseStaysFalse` sets a field to its default and reads the default back. Deleted.

A real defect turned up here. `src/unbound/physics/physics_world_test.cc:HeldInputTest.DefaultInputIsIdempotent` dereferenced an empty `std::optional`, which is undefined behaviour. It is rewritten as `AnUnsetSlotAndAnUnsetAimStayUnset`.

### Dead, disabled or history guards (6 / 8)

- `src/unbound/world/classic_maps_test.cc:ClassicPairTest.StructuresMatchInPlanAndSize`: `GTEST_SKIP` fires for all 9 parameters, so it never asserts. Deleted.
- `src/unbound/world/map_compile_test.cc:MapCompileNoKindMask.SerializeNeverWritesKindMask` guards a field that no longer exists. Deleted with its suite.
- `src/unbound/ui/event_log_test.cc:EventLogLineForTest.NoLineCarriesTheOldSentenceWords` and `src/unbound/ui/tutorial_view_test.cc:SubstituteKeyNamesTest.RemovedSlot3PlaceholderIsLeftVerbatim` guard removed formats and carry history in their names. Deleted.

### Slow-redundant and misplaced smoke (9 / 15)

- `src/unbound/render/surface_nets_band_test.cc:BuildSurfaceNetsBandTest.AStadiumWallMatchesTheDenseMeshWithFewerSamples` runs the manual smoke workload (millions of SDF calls) on every `bazel test //...`. `surface_nets_band_smoke_test.cc` already has it. Deleted.
- `src/unbound/physics/kernel_identity_test.cc:KernelIdentityTest.ScenarioHashIsReproducible` and `SkiLockScenarioHashIsReproducible` simulate each scenario two more times. The committed-hash test already fails on nondeterminism. Merged into the mismatch path.
- `src/unbound/server/snapshot_delta_test.cc:SnapshotDeltaSmokeTest.LossyLinkStreamsDeltasThatRebuildTheHostWorld` repeats a 400-tick lossy-link setup almost line for line. Merged.
- `tools/arm_layout/support_search_test.cc:SupportSearchTest.TheLightSideArmRowsAreWhatTheSearchPrints` reruns a size=large search that `held_search_test` already runs. Deleted.
- `src/unbound/sync/step_dip_codec_test.cc:StepDipCodecTest.TheVersionByteFollowsTheMagic` is a generic wire-header check in a codec file. Deleted; `serialization_test.cc` keeps the one copy.

The word "smoke" also drifts in naming. Dozens of `*_smoke_test.cc` files and `*Smoke*` suites in server, session, shell, world, net, client, tools/arm_layout and tools/course_dims are ordinary unit tests. They have no `manual` tag and are not in `//:smoke`, so the name misleads anyone auditing the smoke stage. None was renamed.

## 3. Systemic causes

The per-group patterns point to a few mechanisms that repeat across the codebase.

1. **Accretion by plan.** A plan that extends a function adds a new suite for the new fields and leaves the old suite in place. Examples: `LookPoseTest` / `LookPoseNeckHipTest`, `ApplyLookPoseTest` / `ApplyLookPoseNeckHipTest`, `ApproachBodyMotionTest` / `...NeckHipTest`, and the two skybox-sun parse/serialize sets in `map_data_test`.
2. **One test per enumerator.** Each new weapon, arm item or config key gets its own copy of a test instead of a row in a loop: per-weapon round trips in `serialization_test`, `RoundTripsTheProtector/MarkerArmItem`, `NeverListsTheShockBatonEither`. New config keys arrive with a set of about seven tests (default literal, parse, bad token, round trip, domain, descriptor, schema).
3. **Spot tests left beside a later sweep.** A table-driven or exhaustive test is added, and the hand-written cases it subsumes stay. Examples: `BoolKeyTest` against the per-key tests, the 64-case funnel sweep against five row tests, and the exhaustive `FlagHandleable` tests against four spot tests. The same shape appears where a fix added a narrow regression test beside a later end-to-end test that covers it (tutorial director). The audit data does not show which round (plan, review, contract gap) added each copy. It only shows that the narrower copy is never removed.
4. **Restating the header in a test.** The header says `static_assert`, "Pure", "Deterministic" or gives a value in Doxygen, and the test repeats it: a runtime copy of the `static_assert`, a call-twice comparison (about 65 such `*Deterministic` / `*Reproducible` / `*OnTwoRuns` tests repo-wide), or a literal pin of the documented value.
5. **The same behaviour in two files of one package.** The weapon-name round trip is in `arm_weapons_test`, `weapon_token_test` and `melee_rows_test`. There are two `IsSmallTest` suites in two binaries. `FoldStatsTest` is split between `game_server_test` and `midair_smoke_test`. Tests in one package test a function from another package (`weapon_parts_test` tested `discDrawRadius` from modelling).
6. **History guards.** Tests prove that removed geometry, formats or tokens stay gone (`*AreGone`, `Old*`, format 84, pre-rename tokens). They conflict with the no-history rule and rarely catch anything.
7. **Measurement probes in unit binaries.** `[measured]` printf tests with no assertion run on every `bazel test //...` (`arm_layout`, `held_arm_model`, `weapon_clearance`, `pack_shell_measure`).

### Process suggestions (for the contracts; no `.claude` file is edited here)

Tester contract:

- Before writing a test, grep the package for tests of the same function. Extend the closest existing test or sweep: add the field, the enumerator or the row. Open a new suite only when no test of that function exists.
- When a new sweep or table-driven test covers older spot tests, delete those spot tests in the same change, and name the deleted tests in the hand-off.
- Never compare a tuning or art constant with its literal. Compare with the named constant, a relation, or a promise in the header. A value the design must hold is either a documented contract in the header or not tested.
- Do not repeat a `static_assert` at runtime. Express compile-time properties (constexpr-ness, constant relations) as namespace-scope `static_assert`s, not as `TEST { static_assert; SUCCEED(); }`.
- No call-twice determinism tests for pure functions. Determinism is held by the kernel-identity hashes and replay tests (decided, see section 4 item 1).
- `[measured]` probes go in a `manual` target, never in a unit target.
- Use the word "smoke" only for tests that are in `//:smoke`.
- Put a test next to the header it exercises, not in the consumer's package.

Reviewer contract:

- For each new test, name the closest existing test of the same function. If the new test asserts nothing the old one does not, it is a finding. If it supersedes the old one and the old one stays, that is also a finding.
- Flag literals equal to a header constant, assertions that cannot fail (self-comparison, restated `static_assert`, default read back), tests with no assertion, and names that describe history.
- Check the net test count of the change. A plan that adds N tests to an area with existing coverage should account for what they supersede.

Loop:

- Run this audit periodically, for example as part of the debt-critic cadence, and track surviving findings per 1,000 tests by module. The modules in the "worst" table are the ones to re-audit first.
- Record the open policy decisions below in `docs/GUIDELINES.md` once the developer decides them, so that testers and reviewers apply them uniformly.

## 4. Not applied

### For the developer to confirm

| Item | Why |
|---|---|
| `src/unbound/animation/tube_switch_test.cc:TubeSwitchMatrixTest.EverySwitchRunsInsideTheBudget`, now `EveryTubeLayoutSwitchesInTheSuitsSwitchDuration` | The `<= 150'000'000` ns check is dropped as a pin of the guidance-CSV switch duration. The test keeps `slotSwitchDuration == describe(suit).slot_switch_duration`. Confirm that 150 ms is not meant as a hard budget for the share-based keys. If it is, make it a named constant in the header. |
| `src/unbound/sync/serialization_test.cc:EveryWeaponByteRoundTripsInEveryLoadoutSlot` | Five per-weapon tests are merged into one loop over `weapon::k_weapons`. The reviewer asked for the developer's approval at merge. |
| Other converted bounds | `ChooseSweepSubstepCountTest` (cap 64 is now a saturation check). The mine's 50/60 m/s landing bracket is now `ALethalLandingRemovesExactlyTheHitpointsLeft`. Bounds-grid default 50 m is now `0 < default <= max`. `ScoreWeightsForTest` exact weights are now orderings. `ClassicMapsTest.HasA512SkyboxFace` is now `HasASkybox`. If any of these numbers is a design contract, restore it as a named constant. |
| `src/unbound/world/play_bounds_test.cc:BoundsStyleTest.DefaultIsOpaqueWithPositiveSpacingAndNoTeamsColour` | The test no longer pins the purple and 1 m, but the Doxygen in `play_bounds.hpp` still states those values. |
| `src/unbound/render/structure_renderer_test.cc:FeatureAndOutlineParamsSitAtTheirGlslOffsets` | Could become `static_assert`s in `structure_renderer.hpp`. |
| `docs/issues/low-26-09-19-05-loadout-weapon-test-gaps.md` | Item (c) (`weapon_token_test` duplicates) is resolved. Item (a) lists `loadout_stats_test` literals that are now removed. Update the issue. |

### Policy decisions held back

1. **Call-twice determinism tests.** About 65 repo-wide. The ones with a covering exact test are deleted (`mail_pattern` ×4, `PackRidgeTest.TheValueIsDeterministic`, `BallisticLaunchDirectionTest`, `ApplyFrontalDamageTest`, `FloorUnderTest.IsPure`, `BuildThrusterClearanceTest.IsDeterministic`). The rest wait for one decision: `thruster_firing_test` ×6, `SwitchPartsTest.IsDeterministic`, `pack_ridge` builds, `ski_dish`, `structure_bounds` ×4, `marker_laser`, and `ForearmHullTest.IsDeterministic`. If the decision is to prune, start with `SwitchPartsTest.IsDeterministic` and `BuildThrusterClearanceTuckTest.IsDeterministic`, the expensive ones. Decided: a test that calls a state-free function twice on the same input and compares the results is deleted; determinism is held by the kernel-identity hashes and the replay tests. A call-twice test stays only where the code under test has mutable hidden state (a cache whose contents depend on earlier calls, a memo, a class's private state, an RNG, the clock or the file system) or is itself a multi-tick replay; a function-local `static const` table or a write-once value built at first use from the arguments alone (`std::call_once`) counts as state-free. All the tests named here are pruned.
2. **`[measured]` probes.** Should `ArmLayoutPromiseTest.EveryRowsHangViolationIsLogged` / `RowsFiringViolationsAreLogged`, `ArmReadyPromiseTest.RowsReadyViolationsAreLogged`, `HeldArmModelTest.TheReportIsMeasured`, `LookPitchViewTest.TheLeftArmOnTheViewRayIsMeasured` and the two `weapon_clearance_test` probes move to `manual` targets? Issues cite their output.
3. **Second readings of `static_assert` predicates.** `ArmorLayoutTest.EverySuitsLayoutKeepsThePerSuitRelations`, `SuitHandTest.HoldsTheStaticAssertedRelations` and five `SuitProportionsTest` cases spell the clauses out. They cannot fail today, but they catch a clause dropped from the predicate. Keep them or delete them as a class.
4. **Header-documented tuning.** `ShieldRegenRateHpPerSecondTest.MatchesTheTunedFormulaAtASamplePoint` and `...EmptyShieldTakesRoughlyThreeAndAHalfSecondsToFillAfterGateOpens` (physics_world_test) check values the header states. `SuitTest.GroundFrictionCoeffStaysCloseAcrossSuitsDespiteDifferingDrag` and `ThrustAccelDecreasesWithSuitWeight` are already listed in ISSUE 26-09-04-01 (c). Either the doc promise goes or the test stays.
5. **Guidance-CSV table cells.** `WeaponTableTest.EveryImpalerRowIsAutomatic`, `ShurikenLauncherRowsAreClassifiedDirectImpact` and `ImpalerFiresBoltDirectImpactExTipFiresBoltExExplosive` pin cells that drive the rating and burst rules. Decide whether these cells are identity or tuning.

### Report-only and move recommendations

| Test | Recommendation |
|---|---|
| `src/unbound/animation/arm_follow_test.cc:ArmAuthoredRateTest.TheReturnTurnsAtEachSharesOwnRateWithBoundariesAtTheShares` | Drop the one self-comparing `EXPECT_NEAR(mid_in * (b - a), unit, ...)` line. Keep the test. |
| `maps/tools/classic_interior_maps_test.py:test_count_within_the_per_map_slack_...`, `test_ten_maps_together_stay_within_half_...` | Implied by `test_box_budget` today, but they hold the fixed fit goal while `BUDGET` ratchets. Keep, or document the redundancy. |
| `src/unbound/physics/weapon_ttk_sim_test.cc:WeaponTtkSimTest.DiscSDirectHitsKillAFreshSuitOnTheModelledShot` | Mostly covered by `EverySlotRow`. Only its one-damage-tick-per-shot check is unique. Fold that check in, then delete. |
| `src/unbound/session/client_session_test.cc:PollMapSwitchSmokeTest.AJoinersPollShowsTheHeldSwitchAndClearsAfterTheMapChange` | A wall-clock UDP test. Its unique checks could move into the warmup poll test. |
| `src/unbound/render/glow_test.cc:GlowTuningTest.RimExponentEnablesTheFalloff` | Make it a `static_assert` beside `k_glow_rim_exponent`. |
| `src/unbound/serve/first_start_test.cc:ApplyDisplaySetupTest.TheSetupMinimumIsTheUiReferenceSize` | Make it a `static_assert` in `first_start.hpp`. It is the only enforcement until then. |
| `src/unbound/world/arx_novena_ta_test.cc:ArxNovenaTaTest.*AreGone` ×5, `katabatic_ta_test.cc` ×3 | These are history guards on hand-edited maps, but some encode real clearances (jump ramps, puddle tops). Rewrite them as positive rules (for example "pile boxes hold only rock features"), then drop the history probes. |
| `src/unbound/world/flat_map_test.cc:FlatGroundMapTest.HeightIsZeroAtTheOriginAndTheCornersWithUpNormals` | Remove the five-index inner loop that the 81-point loop subsumes. |
| `unbound/modelling/suit/forearm_hull_test.cc:ForearmHullTest.IsDeterministic` | Deleted under the determinism decision. |
| Move: `src/unbound/render/spine_foot_test.cc:SpineFootConstantsTest.EachFilletConstantLiesInItsDocumentedRange` | Drop the two tautological reach checks. Make the documented ranges `static_assert`s in `spine_foot.hpp`. |
| Move: `src/unbound/render/sign_mesh_test.cc:SignStrokes.LetterGapIsWiderThanTheInnerGap` | Make it a `static_assert` beside the sign constants, as `sign_mesh.hpp:44-45` already does for relief. |
| Move: `src/unbound/ui/voice_grid_test.cc:VoiceGridTest.GridIsThreeRowsOfColumns` | Make it `static_assert(k_voice_grid_size == 3 * k_voice_grid_columns)` in `voice_grid.hpp`. |
| Move: `voice_grid_test.cc:VoiceGridIndexTest.IsUsableAtCompileTime`, `src/unbound/ui/funnel_panels_test.cc:FunnelPanelsTest.LoadoutRowColumnsAreAConstantExpression` | Keep the `static_assert` at namespace scope and drop the `TEST` wrapper. |
| Move: `unbound/modelling/suit/rail_claw_test.cc:RailClawTest.IsConstexpr`, `thruster_field_test.cc:HeelHullNearestTest.IsUsableInAConstantExpression`, `unbound/modelling/weapon/round_size_test.cc:DrawnRoundRadiusTest.TheRevolverDrawsThePistolsRound` | These are `static_assert` + `SUCCEED()`. Move the `static_assert` to file scope. |
| Move: `tests/render_sim/pack_shell_measure_test.cc:PackShellMeasureTest.*` ×4 | They only print. Tag the `cc_test` `manual` and keep the file, because issues cite its log. |

The policy items in the previous subsection are also report-only.

### Skipped by the editors

| Test | Reason | Follow-up |
|---|---|---|
| `src/unbound/animation/arm_pose_test.cc:ArmPoseFlagPullInTest.StartsAtTheReachTowardGrabbedFromAndEndsInTheFlagCarry` | The coverer in `arm_pose_flag_clearance_test.cc` runs yaw 0 only. | Add the cardinal-yaw loop there, then delete. |
| `src/unbound/physics/projectile_test.cc:IsSmallTest.OnlyChaingunRoundIsSmall`, `TheLauncherShellIsALargeRoundLikeTheGrenade` | `projectile_type_test.cc:IsSmallTest` does not check ball, grenade, mortar or launcher grenade. | Merge into one `IsSmallTest` over every type. The old name contradicts the header. |
| `src/unbound/physics/rubber_round_test.cc:RubberRoundSmokeTest.ImpactRubberRoundLeavesOnePatchThatBouncesAnAgentDroppedOnIt` | Its "bystander gets no x/y push" check exists nowhere else. | Move that check into `rubber_smoke_test.cc`, then delete the test and its helpers. |
| `src/unbound/render/region_wall_mesh_test.cc` clockwise-void tests ×3 | The clockwise void `k_z_span` pentagon case is covered nowhere else. | Add the case to `region_wall_winding_test.cc`, then delete. |
| `src/unbound/server/midair_smoke_test.cc:FoldStatsTest.MidairsAdd` | Outside the editor's file list. | Delete: `CountersAddAndTopSpeedTakesTheMax` now covers midairs. |
| `src/unbound/world/map_compile_test.cc:MapCompileFade.DefaultFadeAlphaIsZero` | The proposed coverer does not check fade alpha. | None; kept. |
| `scripts/depgraph_test.py:PkgOfTest.testTopLevelUnboundTargetsOfOnePackageCollapseTogether`, `unbound/modelling/suit/thruster_field_test.cc:ThrusterForbiddenMaskTest.*` ×5 | The review kept them: each checks something no other test checks. | None. |
| `game_client_test` ×3, `input_lead_test` ×2, `remote_projectile_reconstructor_test` ×1, `kill_list_test` ×1 | Already absent in the worktree, and their coverers are confirmed present. | None. |

## 5. Status

The pruned branch is `sweep/test-prune` (worktree `.claude/worktrees/sweep-c`).
Verified: `bazel build //...` and the full merge gate pass (`tools/run_tests.sh`: 947 of 947 test targets in `//...` and 21 of 21 in `//:smoke`; `unused_deps.py --check`, `dependency-graph.sh --check` and `check_docs_refs.py --check` clean).
Test cases (`TEST`, `TEST_F`, `TEST_P`, `TYPED_TEST` in the sources): 21563 before, 20904 after (659 fewer); `cc_test` targets 921 before, 919 after (`weapon_parts_test` and `hud_overlay_tuning_test` deleted); 244 files changed, 8338 lines deleted and 1293 added.
Two fixes were needed to build, both in the merged cadence tests of `src/unbound/physics/physics_world_test.cc`: the automatic-weapon setup check reads `describe(w).firing.automatic`, and an unused local left by a merge was removed.
No converted or merged test failed, so no test was restored to its main version.
