# PLAN-held-arm-reach: every settled hand-held hold is human-reachable, within the joint limits and clip-free; hand mounts re-searched; the left hand's steady eases in and out instead of snapping

Status: ready (approved by the developer 2026-10-05; runs after PLAN-joint-limits-roll is merged; assumes steps 1 to 4 merged: PLAN-mannequin-skeleton, PLAN-joint-limits, PLAN-thruster-orbs, PLAN-thruster-layout, PLAN-utility-arm-layout, PLAN-arm-weapon-ready, PLAN-anatomy-mesh, PLAN-utility-arm-mesh, PLAN-pack-mounts, PLAN-armor-refit)
High pair: yes (a sim value change with a kernel-hash update; a search whose output is pasted into the suit table; a promise model over ~10^5 poses; a rule change in `humanArmPoses`)
Backlog source: docs/backlog/remodelling-prompt.md, "Step 5: Animate the weapon handover". This is plan 5a of three (5a settled holds, 5b carrier-pair layout, 5c handover motion), after the prerequisite PLAN-joint-limits-roll.
Concept sources:
- `csvs/unbound - armors - public summary.csv` row ",arm array,""... when active the gun is held such that the human arms can aim it and pull the trigger.""" (the right hand reaches the grip of every held gun).
- Same file, row ",targeting laser,""wrist mounted on left arm, thus also available at any time, even when holding any weapon (they are stabilized by the utility arms anyhow)""" (a gun need not be steadied by the left hand at every aim, D-5a-3).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

The draft, quoted (the part this plan delivers):
- "More important is the correct animation of the real arms that shall not clip and move with reasonable speed to human-reachable positions."
- Whole-procedure hint: "Any constraints on parts that will be reworked can be ignored in the former steps." Steps 1 to 4 are frozen. This plan may move only the two hand mounts (`firing[k_hand]`, `firing[k_sidearm]`) and the human-arm hold rules.

## Developer decisions (planning session 2026-10-05, step 5)

- D-5-1 Step 5 is three plans in order: 5a settled holds (this), 5b carrier-pair layout, 5c handover motion. PLAN-joint-limits-roll runs first.
- D-5-2 Hand-held switches keep 150 ms. "Reasonable speed" is the relative rule of PLAN-arm-weapon-ready R5 applied to the human arms (5c; this plan has no motion over time except the steady release, which it bounds over aim).
- D-5-3 The joint-limit table is a test-time promise: "All the tests shall be compile-time/by test suite, NO runtime overhead for collision checking, ever." Nothing in the app loads a table or checks a collision. "Edge cases might be checked by anatomy and greenlit": a pose that the table rejects but which is anatomical (`limbWithinAnatomy`) and clears the trunk by the exact check is accepted and logged.
- D-5-4 The switch choreography stays (5b, 5c): the pair hands the incoming gun down to the right-hip key; the right hand takes it; the left hand takes the outgoing gun; the pair takes it back beside the left flank.
- D-5a-1 The right hand's reach to the grip is fixed by re-searching the hand mounts: `firing[k_hand]` and `firing[k_sidearm]` move, as a sim change with one kernel-hash commit (the PLAN-utility-arm-layout pattern).
- D-5a-2 The left hand's steady has a computed range per gun, asserted, and at its edges eases to and from the ready pose instead of snapping.

## Developer decisions after stop condition (1) (2026-10-12)

Priorities, in order: (1) the gun is held realistically by the right hand; the second hand is not always needed, light guns may be steadied only in convenient places; (2) the aim stays as central as possible (projectiles leaving 15-20 cm right of the eye are a serious concern); (3) no clipping: better one hand on the gun than a clip; (4) a snapping left hand is the least concern.
They amend the plan as follows and override any conflicting line below:
- DD-1 The right hand's settled grip (reach within `k_hold_reach_fraction`, joint limits or greenlight, no clip of the right arm with body, legs or gun) is A4's hard part on `k_full`.
- DD-2 The left hand is optional. Each gun (per suit) gets a steady pitch interval, possibly empty, computed by the tool and pasted as compile-time data next to the mounts (no runtime collision check, D-5-3). Inside it the left hand steadies clip-free (no `k_arm_gun`, no `k_limb`, within limits) on `k_full`; outside it the weight eases to the ready pose with the step-2 band. First try a steady palm placement that keeps the forearm's wrist end out of the gun; only where that fails does the interval shrink.
- DD-3 A5 becomes: each gun's steady interval is one interval (may be empty), printed; the palm moves at most 25 mm per 0.1 deg within +-85 deg. "Steadied at level aim for every small and medium gun" is dropped.
- DD-4 The hand-mount search may move `firing[k_hand]` and `firing[k_sidearm]` forward, back, up and down, but never further right than today's row value per suit; among equal results it takes the smallest right offset. Its objective counts the right-hand violations; the left hand's are resolved by DD-2.
- DD-5 If the right hand still falls short of the grip looking steeply up under DD-4, the pitches above the lowest failing one are a measured exemption (logged, issue filed), not a stop.
- DD-6 (after steps 5-7) The impaler right-arm anatomy residual on the driven poses (airborne, skiing, crouch, walking; 2/808/822 entries) is fixed by changing the impaler grip, not accepted as an exception and not by widening the anatomy roll window. Promise C (`weapon_clearance_test`, no gun enters the body airborne) stays.
- DD-7 (after steps 5-7) The steady interval is the clean run of grid pitches that contains level aim, else empty (no "longest run" fallback): a gun without a clean level-aim run is held one-handed at every pitch.
- DD-8 (fix round 1) Past the right hand's reach the right hand eases off the grip, the way the steady hand releases: its target is pulled back to a reachable point, so neither the forearm nor the hand enters the held gun at any pitch. The arm-into-gun check (k_arm_gun) is not exempted; the DD-5 exemption stays k_reach only, and a hand off the grip at steep upward aim is accepted. No sim change.
- DD-9 (fix round 2) The right hand's release is a per-suit, per-gun grip interval, like the steady interval: a compile-time top pitch (searched over every body motion of the full held set, written next to the steady intervals) up to which the right hand grips; above it the grip eases off over the same 5 degrees as the steady and stays off up to +89 (one-way in pitch, no re-grip). It replaces the per-suit exemption pitch of DD-5: A4 asserts the right hand's grip below each gun's top and exempts k_reach above it. Looking down is not part of the interval (the upright body is not covered). No sim change.
- Future, not this plan: a second steadying hold on the left of the gun models; the left hand following a target within its constraints instead of snapping.

## Planner decisions for this plan

- H1 **One hold seam.** The settled two-arm hold for a given held box is a public function, `settledHoldArms`. `humanArmPoses` calls it with `firingWeaponPose`. The promise model and the search call it with a box built from a candidate mount (`detail::weaponPoseAt(detail::mountPoint(...))`, PLAN-utility-arm-layout). So the model evaluates exactly the runtime rule, with no second implementation.
- H2 **Comfortable reach.** A gripping hand's wrist target lies within `k_hold_reach_fraction` = 19/20 of the arm's reach. This is the same fraction the steadying hand already uses (`k_steady_reach_fraction`), so neither arm locks straight. The laser arm keeps its documented 49/50 and is exempt from the reach rule (it points by design).
- H3 **Steady weight from the reach margin.**
  - `m = R · k_steady_reach_fraction − d_min`, where `d_min` is the left shoulder's distance to the nearest point of the steadying edge.
  - The weight is `w = 3s² − 2s³` of `s = clamp(m / k_steady_release_band, 0, 1)`, with `k_steady_release_band = 50 mm`. Engineering: at a ~0.6 m reach, 50 mm is about 5° of pitch, so the release reads as a deliberate let-go, not a pop.
  - `w` is continuous in the aim and the body motion because `d_min` is. No range table is stored, so there is no runtime lookup (D-5-3).
- H4 **Two evaluation sets.**
  - The search set: standing at every pitch of `k_arm_layout_pitches` (37), laser off and on, every gun of the hand-held set.
  - The full set adds the driven-motion families of PLAN-mannequin-skeleton's A7 (`drivenSet` of `body_no_clip_test.cc`, moved into the library) for the largest gun of each carrier class and the pistol.
  - The search is cheap enough to iterate. The full set is the assertion.
- H5 **Clearance checked here.** The checks are core layer, as PLAN-utility-arm-layout L4 does for hand-held guns:
  - arm vs trunk: the table, or the greenlight;
  - arm vs other limbs: `bodySelfOverlaps`;
  - arm vs held gun: the upper arm, elbow and forearm against the gun's parts; both hands are exempt, since the right hand wraps the grip and the steady hand's contact is promised by `humanArmPoses`.
- H6 Reload and melee arm motion, and every switch pose, are 5c's. This plan measures reload and melee in its report only.

## Goal

When a player holds a side arm, small or medium gun, the right hand truly holds the grip, and the left hand steadies the gun or rests. Neither arm passes through the body, the other arm or the gun, and both stay inside human joint ranges. This holds at every aim and in every body motion the game produces. Where the left hand cannot steady (steep aims, big guns on the heavy), it lets go smoothly. This closes the measured reach shortfalls of PLAN-mannequin-skeleton (up to 38 mm standing on the light) and the 7 to 33 mm impaler hand clips. Plan 5c's handover then ends in poses that are already proven.

## Scope

- In:
  - `settledHoldArms` (H1), with `humanArmPoses` routed through it for the settled hold.
  - The eased steady release (H3) in `humanArmPoses`, `k_steady_release_band` and `steadyWeight`.
  - `k_hold_reach_fraction` (H2).
  - `drivenMotionSet` moved from `body_no_clip_test.cc` into `animation:held_arm_model`, with the test calling it.
  - The promise model `animation:held_arm_model`: `heldArmReport`, its violation kinds and the greenlight list.
  - The hand-mount search stage in `tools/arm_layout` (`--hands`), the searched rows, the hash commit, the assertions and the report.
  - Two scene scripts at 720p.
- Out (do not add):
  - Switch, hand-over, unequip, reload and melee poses (5c; reload and melee are reported only, H6).
  - Carrier pairs (5b).
  - Runtime table loading or any runtime check (D-5-3).
  - Arm-slot, large-carrier and grapple holds (both human arms ready or laser there; they are covered only through the laser rows of this plan's sets).
  - Moving any mount other than `firing[k_hand]` and `firing[k_sidearm]`.
  - Changing the hand, grip or trigger geometry, the steady placement along the gun (the `k_steady` row), the inner-reach rule or the elbow hints.
  - Side arms in the utility arm.

## Current state (after steps 1 to 4 and PLAN-joint-limits-roll)

- `src/unbound/animation/human_arm_pose.hpp`:
  - `HandHold`, `HandGrip`, `HumanArmPose`, `HumanArmPoses`, `palmCenter`, `HandTarget`, `blendedHand`, `readyArmPose`, `solvedArmPose`, `gripPalmPoint`, `leftSteadyPoint(box, left_shoulder, max_reach)`;
  - `k_steady_reach_fraction` 19/20, `k_laser_reach_fraction` 49/50, `k_outgoing_hand_pass`;
  - `humanArmPoses(state, aim, now, motion)` with its long Doxygen. "Holds from `c_class`" are: side arm → right grip, left ready; small/medium → right grip, left `k_steady` or `k_ready` when `leftSteadyPoint` is `nullopt` (the snap); laser → left `k_laser`.
  - The "Steadying ranges" paragraph (measured, not promised: 14 / 150 / 170 off pitches). The inner-reach measurement.
  - Since PLAN-utility-arm-layout: the medium carrier takes the small rules, with one hand-over key `k_hand_over` at the right hip.
- `src/unbound/physics/weapon_pose.hpp`:
  - `firingWeaponPose`, whose Doxygen carries the stale "up to 37.7 / 21.7 / 25.8 mm beyond reach" figures (ISSUES "Mannequin-skeleton leftovers" (c));
  - `detail::mountPoint` and `detail::weaponPoseAt` (PLAN-utility-arm-layout, bit-identical to `firingPoint`/`firingWeaponPose`);
  - `detail::handMountViolations(suit, body, hand, sidearm)` (the core-layer gun clearance, asserted empty).
- `unbound/modelling/suit/suit_geometry.hpp`: the `firing` table, `firingGrowsWithSuit`, `derivedSteepStandoffs` (reads `firing[k_hand]`).
- `tools/arm_layout/`: `layout_search` with the hand-mount descent (objective `handMountViolations`, then L1 from the row; moves ±5, ±10, ±20, ±40; admissibility and growth relation), `search --suit ... [--verbose]`.
- `src/unbound/animation/body_no_clip_test.cc`: `Family`, `drivenSet(suit, weapons, slot)`, `heldGuns`, `placed`, and the A7 measurement `TheHeldSetIsMeasured`.
- `src/unbound/animation/joint_limits.hpp`: `JointLimitTable`, `parseJointLimitTable`, `withinJointLimits`, `limbWithinAnatomy`, `withinAnatomy`. The baked tables are `src/unbound/animation/joint_limits_<suit>.jlt` (`:joint_limit_tables`), read from the runfiles in tests.
- `src/unbound/animation/body_overlap.hpp`: `bodySelfOverlaps(state, pose, layer, lattice_mm)`, `partsAdjacent`.
- ISSUES "Mannequin-skeleton leftovers" (f)(c): reach shortfall standing 37.96 / 21.91 / 25.15 mm, skiing, airborne and walking figures, upright reach, steadying pitches off `k_steady` 14 / 150 / 170, A7 worst depth (impalers 7 to 33 mm, hand-hand or forearm-hand). Item (c) of the same entry (stale Doxygen figures).

## Design

### 1. The hold seam (animation, `human_arm_pose.hpp`)

- `settledHoldArms(state, aim, held, motion)` returns both arms for a settled hold (no switch in progress, no reload, no melee) of the current slot's gun posed as `held`:
  - The "Holds from `c_class`" rules of `humanArmPoses`, with `B` = `held` and its half extents replaced by `weaponFrameVec(weaponGripHalfExtents(weapon))`.
  - The laser rule, and the eased steady (§2).
  - For `k_large`, `k_arm`, `k_melee` and `k_none` it ignores `held` and returns the ready (or laser) arms.
- `humanArmPoses` equals `settledHoldArms(state, aim, firingWeaponPose(state, aim, current), motion)` whenever the switch is complete (`slotSwitchProgress == 1`), no reload is engaged and no melee swing is in flight. Its switch, reload and melee rules read their settled targets from the same helpers, so the incoming target `T_left` of a switch is the eased steady target.
- This is a pure refactor except for §2, so the first commit leaves every existing test green.

### 2. The eased steady (animation)

- `d_min` is the distance from the left shoulder (`T`'s left upper-arm origin) to the steadying segment `[A, F]` of `B'` (the `k_steady` row's moved box; the same segment `leftSteadyPoint` searches).
- `m = R · k_steady_reach_fraction − d_min`, with `R = upper_arm_length + forearm_length`.
- `steadyWeight(m) = e(clamp(m / k_steady_release_band, 0, 1))`, with `e(s) = 3s² − 2s³`.
- Left target for a small or medium gun, laser not shown:
  - `w == 0`: `ready_T`, hold `k_ready`;
  - `w > 0`: `blendedHand(ready_T, steady_T, w)`, with `steady_T` the `k_steady` target of today's rule (it exists, because `m > 0` puts a point of the segment within reach); the hold is `k_steady` when `w >= 1/2`, else `k_ready`.
- At `w == 1` (every pose with `m >= k_steady_release_band`) the target is exactly today's steady target, so every steady statement in the Doxygen stays.
- The "Steadying ranges" paragraph is replaced by the promise (A5) and the rule above.

### 3. Promise model (animation, new `src/unbound/animation/held_arm_model.hpp/.cpp`, target `:held_arm_model`)

Cases:
- `HeldMotionFamily { k_standing, k_walking, k_skiing, k_airborne, k_crouch }`.
- `drivenMotionSet(suit, weapons, slot)` is today's `drivenSet` of `body_no_clip_test.cc`, moved verbatim, with the same states, motions and labels. The test calls it, and its measured output is unchanged.
- `heldCases(suit, HeldCaseSet set)` builds every case as `{state, aim, motion, family, pitch_deg, laser, carrier, weapon, label}`:
  - The guns are the hand-held set of `handMountViolations`: for every carrier class `c` of `k_side_arm`, `k_small`, `k_medium` the suit has, every weapon whose category ranks `<= c`, placed alone in `k_weapon_1` (with the melee in its slot) so its carrier is `c`. `placed` from the test moves here too.
  - `k_search`: every gun, standing (`bodyMotionTarget` of the grounded, not skiing state at that aim), at every pitch of `k_arm_layout_pitches`, laser off and on.
  - `k_full`: `k_search`, plus for the largest gun of each class (`largestWeaponOf`, as `heldGuns`) and the pistol, every case of `drivenMotionSet`, laser off and on.
- Every case is settled: `slots.switched_at` far in the past, no reload, no melee.

Evaluation of one case, with the held box `H` (the table's `firingWeaponPose`, or a candidate box, below) and `arms = settledHoldArms(state, aim, H, motion)`:
- The pose `S` = `posedSkeleton` of the state with the arms replaced by `arms` (the skeleton built as `posedSkeleton` builds it from `humanArmPoses`; a `detail::skeletonWithArms(state, aim, arms, motion)` helper in `skeleton_pose.hpp` is factored out of `posedSkeleton` for this, bit-identical).
- Violations, per arm `a` (left, right) that is not `k_ready` (the ready arm is PLAN-joint-limits' A5):
  - `k_reach`: a `k_grip` or `k_steady` arm whose wrist target `P − f'·o` lies farther than `k_hold_reach_fraction · R` from its shoulder.
  - `k_limits`: `withinJointLimits(table, S).limb_ok[a]` is false, and the greenlight fails. The greenlight is: `withinAnatomy(table, S).limb_ok[a]` is true AND `bodySelfOverlaps(state, S, k_core, 2.0)` has no pair between a part of arm `a` (`k_shoulder_joint` excluded; `k_upper_arm`, `k_elbow_joint`, `k_forearm`, `k_hand`, `k_wrist_joint` of that side) and a trunk part. A greenlit pose is recorded in the report's `greenlit` list, not as a violation.
  - `k_limb`: `bodySelfOverlaps(state, S, k_core, 2.0)` has a pair between a part of arm `a` and a part of the other arm or of a leg (non-adjacent by `partsAdjacent`, as that function already filters).
  - `k_arm_gun`: a sample of arm `a`'s core upper arm, elbow ball or forearm lies inside a part of the held gun (`weaponPartPoses(H, weapon, 0, 0, 0, carrier)`, the trigger box included). Samples are every 5 mm along each capsule axis; a sample is inside when the gun part's signed box distance at it is below the capsule's radius there. The elbow ball is one sample with its radius. Hands are exempt (H5).
- A case with any violation gives one entry per `(arm, kind)` with the worst depth (mm; 0 for `k_limits` and `k_reach`, the excess for `k_reach`).

Results:
- `HeldArmReport { std::vector<HeldArmViolation> violations; std::vector<HeldArmCase> greenlit; }`, both sorted by (carrier, weapon, family, pitch, label, arm, kind).
- `heldArmReport(table, suit, set)` evaluates with the table's own mounts.
- `heldArmReportFor(table, suit, set, hand, sidearm)` evaluates with candidate mounts: `H = detail::weaponPoseAt(detail::mountPoint(feet, aim.frame, mount, eye, shoulder_up, steep), aim, weapon)`, with `mount` = `hand` for small and medium carriers and `sidearm` for side arms, and `steep` the candidate's `derivedSteepStandoff`. For the table's mounts it equals `heldArmReport` (consistency, A3).

### 4. Search (tools/arm_layout, hand stage)

- `searchHeldMounts(type, table)` replaces the hand-mount descent of PLAN-utility-arm-layout's search with the same descent and a wider objective:
  - State: `(hand.right, hand.forward, hand.up)` first, then `(sidearm.right, .forward, .up)`, each descended to its fixed point in that order, then once more both (until neither improves).
  - Objective (lexicographic):
    - `handMountViolations(suit, body, hand, sidearm).size() + heldArmReportFor(table, type, k_search, hand, sidearm).violations.size()`;
    - then the L1 distance from the row's current mounts (mm).
  - Moves, admissibility, the growth relation against the previous suit's searched mounts, ties and the "apply only if strictly better" rule are as PLAN-utility-arm-layout Design §5 "Hand mounts".
  - Start: the row's mounts.
- Binary: `bazel run //tools/arm_layout:search -- --suit light|medium|heavy --hands [--verbose]`. It reads the suit's baked table from the runfiles. It prints the two `.firing` entries ready to paste, the counts, and with `--verbose` every remaining violation as `carrier weapon family pitch laser arm kind depth`, then the greenlit list. Suits run light, medium, heavy (growth relation), as there.
- `HeldMountSearchResult { FrameOffsetMm hand; FrameOffsetMm sidearm; std::size_t mount_violations; std::size_t held_violations; I64 distance; }`. Deterministic.

### 5. Simulation

- `firing[k_hand]` and `firing[k_sidearm]` of each suit become the tool's output. The muzzle, every launch basis and `derivedSteepStandoffs` follow.
- `k_kernel_identity_hash` is updated in one commit: "sim change: hand mounts are reachable by the human arms (PLAN-held-arm-reach)".
- `firingWeaponPose`'s Doxygen: the "beyond reach" figures are deleted. It states that the hand mounts are searched so `heldArmReport` is empty (A4).

### 6. Report (not asserted)

A `[measured]` test prints per suit:
- the steady range per gun at standing: the pitch interval, at 0.1° steps over [−89, 89], on which `steadyWeight == 1`;
- the greenlit count and the first ten greenlit cases;
- for reload (`k_pistol_magazine`, `k_shotgun_break`, every progress k/20) and melee (every progress k/20) at standing and pitches −45, 0 and 45: the `k_limits`, `k_limb` and `k_arm_gun` counts with the same predicates.

The run log records them; 5c reads them.

### 7. Scene shots (art critic; `--size 1280x720` only, STATUS "Scene viewer" rule)

Output under `generated/sv/held-arm-reach/<script>/<suit>/`. Each script builds `//tools/scene_viewer` first and passes `--suit-model body`. Gun names are the scene viewer's weapon names; the coder writes into each script the largest small and medium gun of each suit (`largestWeaponOf`, as the test).

| Script | What | Settings |
|---|---|---|
| `held_a_holds.sh` | Settled holds per suit: pistol, largest small, largest medium (medium and heavy), at pitches −89, −45, 0, 45, 89 | `--weapons melee,<gun>`, `--do "switch:1@0,look:0,<p>@0"`, `--at 300`, cameras `side` and `front`; once more at pitch 0 with `--laser` |
| `held_b_steady_release.sh` | The left hand letting go across the steady range's upper edge | heavy, the largest medium gun and the ball launcher (the gun with today's narrowest range), `--do "switch:1@0,look:0,<p>@0"` with `<p>` from the report's upper edge −8° to +8° in 2° steps, `--at 300`, camera `side` |

### Public API sketch

```cpp
// src/unbound/animation/human_arm_pose.hpp

/// \brief The share of the arm's reach (`upper_arm_length + forearm_length`) within which a
///   gripping or steadying hand's wrist target must lie for a settled hold (PLAN-held-arm-reach
///   H2; the steadying hand's own `k_steady_reach_fraction`).
inline constexpr double k_hold_reach_fraction = 19.0 / 20.0;

/// \brief The reach margin over which the left hand's steady eases out (PLAN-held-arm-reach H3;
///   engineering: about 5 degrees of pitch at a 0.6 m reach).
inline constexpr MilliMeterF64 k_steady_release_band = 50.0 * mm;

/// \brief The left hand's steady weight for reach margin `margin` (mm): `e(clamp(margin /
///   k_steady_release_band, 0, 1))` with `e(s) = 3 s^2 - 2 s^3`. 0 for `margin <= 0`, 1 for
///   `margin >= k_steady_release_band`, strictly increasing between, `C^1`. Pure.
[[nodiscard]] constexpr double steadyWeight(MilliMeterF64 margin);

/// \brief The reach margin of the left hand on the held box `held` of weapon `weapon` on
///   carrier `carrier`: `R * k_steady_reach_fraction - d_min`, `d_min` the distance from
///   `left_shoulder` to the steadying segment `[A, F]` of the `k_steady` row's moved box (the
///   segment `leftSteadyPoint` searches), `R` the suit's arm reach. Positive exactly when
///   `leftSteadyPoint` of that box with `R * k_steady_reach_fraction` is not `nullopt` (up to its
///   1e-6 mm end tolerance). Continuous in `held` and `left_shoulder`. Pure.
/// \pre `held`'s axes unit and orthogonal; `suit` valid; `weapon` carried by `carrier`.
[[nodiscard]] MilliMeterF64 steadyMargin(suit::SuitType suit, WeaponBoxPose const& held,
    weapon::WeaponType weapon, weapon::WeaponCategoryType carrier, Vec3<Length> const& left_shoulder);

/// \brief Both human arms of a settled hold of `state`'s current slot with its gun posed as
///   `held` (no switch in progress, no reload, no melee swing): the "Holds from `c_class`" rules
///   of `humanArmPoses` with `B = held` (half extents replaced by the grip envelope), the laser
///   rule, and the left hand's eased steady (PLAN-held-arm-reach Design §2): for a `k_small` or
///   `k_medium` carrier without the laser, with `w = steadyWeight(steadyMargin(...))`, the left
///   target is the ready target at `w == 0` (`k_ready`) and `blendedHand(ready, steady, w)`
///   otherwise (`k_steady` from `w >= 1/2`); exactly today's steady target at `w == 1`. For
///   `k_large`, `k_arm`, `k_melee`, `k_none` `held` is ignored. Every "Consequences" statement of
///   `humanArmPoses` holds for the result. Pure.
/// \pre as `humanArmPoses`; `held`'s axes unit and orthogonal.
[[nodiscard]] HumanArmPoses settledHoldArms(PlayerState const& state, WeaponAim const& aim,
    WeaponBoxPose const& held, BodyMotion const& motion = {});

/// \brief (changed) ... whenever `slotSwitchProgress(state, now) == 1`, no reload is engaged and
///   no melee swing is in flight, equal to `settledHoldArms(state, aim, firingWeaponPose(state,
///   aim, current), motion)`; a switch's incoming left target is `settledHoldArms`' left target.
///   The "Steadying ranges" paragraph is replaced by: the steady is promised as
///   PLAN-held-arm-reach A5 states ...
[[nodiscard]] HumanArmPoses humanArmPoses(PlayerState const& state, WeaponAim const& aim,
                                          TickPoint now, BodyMotion const& motion = {});

// src/unbound/animation/skeleton_pose.hpp
namespace detail {
/// \brief `posedSkeleton(state, aim, now, motion)` with its arm bones built from `arms` instead
///   of `humanArmPoses(state, aim, now, motion)`; `posedSkeleton` calls it (bit-identical). Pure.
/// \pre as `posedSkeleton`.
[[nodiscard]] SkeletonPose skeletonWithArms(PlayerState const& state, WeaponAim const& aim,
    HumanArmPoses const& arms, BodyMotion const& motion = {});
}

// src/unbound/animation/held_arm_model.hpp  (new target :held_arm_model)

/// \brief The body-motion families of the driven set (PLAN-mannequin-skeleton A7).
enum class HeldMotionFamily : U8 { k_standing, k_walking, k_skiing, k_airborne, k_crouch };

/// \brief One driven state: the player state, its aim, the body motion, family, view pitch
///   (degrees) and a label naming the sample.
struct DrivenMotion { PlayerState state; WeaponAim aim; BodyMotion motion; HeldMotionFamily family;
                      double pitch_deg; std::string label; };

/// \brief The driven set of `suit` holding `weapons` with `slot` current (moved verbatim from
///   body_no_clip_test.cc `drivenSet`): standing at -89, -60, -45, -30, 0, 30, 45, 60, 89;
///   walking just above the walk gate, at 3 m/s and at the top run speed, 8 directions, pitches
///   -45, 0, 45, stride phases k/16; skiing locked or not, the normal level or tilted 30 degrees
///   either side, foot lift 0 or the maximum, pitches -45, 0, 45; airborne at 0, 10, 20, 40 m/s
///   in 8 directions, pitches -45, 0, 45; the crouch drop at its cap at -45, 0, 45. Motions are
///   `bodyMotionTarget` of each state with the listed overrides. Deterministic order. Pure.
/// \pre `suit` valid; `slot < k_inventory_slot_count`; `weapons` fit `suit`.
[[nodiscard]] std::vector<DrivenMotion> drivenMotionSet(suit::SuitType suit,
    SlotWeapons const& weapons, InventorySlot slot);

/// \brief Which cases `heldCases` builds (PLAN-held-arm-reach H4).
enum class HeldCaseSet : U8 { k_search, k_full };

/// \brief One settled-hold case: a driven state with the gun `weapon` alone in `k_weapon_1` (its
///   carrier `carrier`), `laser` shown or not.
struct HeldArmCase { DrivenMotion driven; weapon::WeaponCategoryType carrier;
                     weapon::WeaponType weapon; bool laser; };

/// \brief The cases of `set` for `suit` (Design §3): the guns are every weapon whose category
///   ranks at or below a carrier class `c` in {`k_side_arm`, `k_small`, `k_medium`} the suit has,
///   each on carrier `c`; `k_search` is every gun standing (`bodyMotionTarget`, grounded, not
///   skiing) at every pitch of `k_arm_layout_pitches`, laser off then on; `k_full` adds, for the
///   largest gun of each class (`largestWeaponOf`) and the pistol, every `drivenMotionSet` state,
///   laser off then on. Every case is settled. Deterministic order. Pure.
/// \pre `suit` valid.
[[nodiscard]] std::vector<HeldArmCase> heldCases(suit::SuitType suit, HeldCaseSet set);

/// \brief What a settled hold violates (Design §3): `k_reach` a gripping or steadying wrist
///   target beyond `k_hold_reach_fraction` of the reach; `k_limits` outside the joint-limit table
///   and not greenlit; `k_limb` a core overlap with the other arm or a leg; `k_arm_gun` the upper
///   arm, elbow or forearm inside the held gun.
enum class HeldArmViolationKind : U8 { k_reach, k_limits, k_limb, k_arm_gun };

/// \brief One violation: the case, the arm (`k_left`/`k_right`), the kind and its worst depth
///   (mm: the overlap depth, the reach excess, 0 for `k_limits`).
struct HeldArmViolation { HeldArmCase where; BodySide arm; HeldArmViolationKind kind; double depth_mm; };

/// \brief The violations and the greenlit cases (a non-ready arm outside the table's allowed
///   leaves but `withinAnatomy` and clear of every trunk part by `bodySelfOverlaps(..., k_core,
///   2.0)`), each sorted by (carrier, weapon, family, pitch, label, laser, arm, kind).
struct HeldArmReport { std::vector<HeldArmViolation> violations; std::vector<HeldArmCase> greenlit; };

/// \brief `heldArmReportFor` with `suit`'s own `firing[k_hand]` and `firing[k_sidearm]`. Pure,
///   deterministic. \pre `table.suit == suit`.
[[nodiscard]] HeldArmReport heldArmReport(JointLimitTable const& table, suit::SuitType suit,
                                          HeldCaseSet set);

/// \brief The report of `set` with the held box of every case built from the candidate mounts
///   (`hand` for small and medium carriers, `sidearm` for side arms, with that candidate's steep
///   standoff): `detail::weaponPoseAt(detail::mountPoint(...), aim, weapon)`, then
///   `settledHoldArms` and the predicates of Design §3, each arm that is not `k_ready` checked.
///   For the row's own mounts it equals `heldArmReport`. Pure, deterministic.
/// \pre `table.suit == suit`; the mounts satisfy the row relations (`hand.right > 0`, `up < 0`,
///   `forward > 0`; the side arm's signs).
[[nodiscard]] HeldArmReport heldArmReportFor(JointLimitTable const& table, suit::SuitType suit,
    HeldCaseSet set, FrameOffsetMm hand, FrameOffsetMm sidearm);

// tools/arm_layout/layout_search.hpp  (addition)
struct HeldMountSearchResult { FrameOffsetMm hand; FrameOffsetMm sidearm;
    std::size_t mount_violations; std::size_t held_violations; I64 distance; };
/// \brief The hand-mount descent of PLAN-held-arm-reach Design §4 on `type`'s row: every visited
///   state admissible; `mount_violations == handMountViolations(...).size()` and `held_violations
///   == heldArmReportFor(table, type, k_search, hand, sidearm).violations.size()` for the result;
///   their sum not above the start's. Deterministic. \pre `type` valid; `table.suit == type`.
[[nodiscard]] HeldMountSearchResult searchHeldMounts(suit::SuitType type, JointLimitTable const& table);
```

## Acceptance criteria

Each holds for every suit, every hand-held carrier class the suit has, laser off and on.

- A1 `settledHoldArms` exists, and `humanArmPoses` equals it on every settled state (bit for bit). The refactor commit leaves every existing test green, and so does `detail::skeletonWithArms`.
- A2 The rows' `firing[k_hand]` and `firing[k_sidearm]` are the tool's output (or a logged hand edit). `handMountViolations` stays empty (PLAN-utility-arm-layout A9). The hash changes once, in the named commit.
- A3 Consistency: `heldArmReportFor` with the row's mounts equals `heldArmReport` on `k_search`.
- A4 `heldArmReport(table, suit, k_full).violations` is empty: asserted, with the baked table of the suit. So every settled grip is within 19/20 of the reach, every non-ready arm is in the table or greenlit, and no arm clips the other arm, a leg or the held gun.
- A5 Steady:
  - At standing and pitch 0, `steadyWeight == 1` for every small and medium gun (each gun is steadied at level aim).
  - For each gun, the standing pitches with `steadyWeight == 1` form one interval (no gaps), printed (Design §6).
  - The release is smooth: over standing pitch sweeps at 0.1° steps, no step moves the left palm more than 25 mm (engineering; today's snap moves it by hundreds).
- A6 The greenlit list is printed per suit, and its count is recorded in the run log. It is not asserted (D-5-3: greenlit is allowed).
- A7 ISSUES "Mannequin-skeleton leftovers" (f)(c) reach-shortfall, steadying and A7-depth items are closed by A4 and A5, and item (c) by Design §5's Doxygen. `TheHeldSetIsMeasured` either asserts A4's `k_limb` part or is deleted in favour of A4.
- A8 `tools/run_tests.sh`, `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check` pass. The two scripts run at 1280×720 into `generated/sv/held-arm-reach/`.

## Test contract

Never pin the searched mounts, `k_steady_release_band`'s effect on a specific gun's range, the steady ranges, or the greenlit count. Pin `k_hold_reach_fraction == k_steady_reach_fraction` and `steadyWeight`'s formula (documented contracts).

- `steadyWeight`: 0 at and below 0; 1 at and above the band; 1/2 at half the band; zero slope at both ends (finite difference); strictly increasing inside.
- `steadyMargin`:
  - positive exactly when `leftSteadyPoint(B', shoulder, R · k_steady_reach_fraction)` is not `nullopt`: a shoulder far from the box (negative), on the segment's near side (positive), and exactly at `R · k_steady_reach_fraction` from the nearest point (0 within 1e-6 mm);
  - continuous under a small translation of the shoulder (1e-3 mm moves the margin by at most 1e-3 mm, plus 1e-9).
- `settledHoldArms`:
  - equals `humanArmPoses` on settled states (every suit, carrier class, pitch −89, 0, 89, laser off and on, a non-zero motion);
  - `held` ignored for `k_large`, `k_arm`, `k_melee` and `k_none`;
  - `w == 1` gives today's `k_steady` target; `w == 0` gives the `k_ready` arm exactly; in between, the left palm is on the blend of the two targets, with the hold switching at 1/2.
- `humanArmPoses` switch rule: during a small switch, the incoming left target after `t = 1/2` blends toward `settledHoldArms`' left target (for a gun whose steady weight is strictly between 0 and 1 at that aim).
- `detail::skeletonWithArms`: `posedSkeleton` equals it with `humanArmPoses`' arms, bit for bit.
- `drivenMotionSet`: the case count and labels equal the former test-local set (count asserted against an independent count from the documented loops; labels unique).
- `heldCases`: `k_search` holds `37 × 2 × (number of hand-held guns)` cases, every one settled and standing; `k_full` contains `k_search`; every gun's `carrierClass` in its case equals the case's carrier.
- `heldArmReport` / `heldArmReportFor`:
  - A3 consistency;
  - A4 on each suit (a `size = "large"` test reading the baked table from the runfiles);
  - hand-made breaks, each giving the named kind:
    - a hand mount 300 mm farther forward gives `k_reach` (right arm);
    - a hand mount moved 150 mm toward the body's centre line and 150 mm down gives `k_arm_gun` or `k_limits`;
    - a mount on the left of the centre line (right hand crossing the body) gives `k_limb` or `k_limits`;
  - a greenlit case exists in a hand-made table whose arm tree blocks everything (every node `k_blocked`): with that table, the standing level hold of the pistol is greenlit, not a violation;
  - sorted and deterministic.
- `searchHeldMounts`: determinism; the documented recount; admissibility (row relations, growth relation); the light run is required in the test (may be `size = "large"`).
- Steady (A5): the three statements, on the row's mounts.
- Sim:
  - every physics test keeps passing except those whose subject is a hand or sidearm mount value; those are rewritten to relations;
  - the hash test is updated in the named commit only.
- Smoke: a `stepWorld` scenario with one agent per suit. Each draws the pistol, a small gun and (medium, heavy) a medium gun, then sweeps the view pitch from −89 to 89 and back over 4 s while standing, and repeats while walking at 3 m/s.
  - Every frame's `humanArmPoses` is finite.
  - On every settled frame the right wrist is on its target and within `k_hold_reach_fraction · R`.
  - Between consecutive settled frames the left palm moves at most `25 mm × (pitch change in tenths of a degree, at least 1) + the gun's own displacement at the palm` (the gun moves with the aim; the bound catches snaps, not following).
- Must not be tested:
  - the mount values;
  - the band's value beyond the formula;
  - which specific poses are greenlit;
  - reload, melee and switch poses (5c);
  - generation time of the tables.

## Playtest steps

Settings: each suit, 1280×720, third person (side and front) and first person, loadout with the pistol, the largest small gun and (medium, heavy) the largest medium gun.

1. Hold each gun and sweep the view slowly from straight down to straight up.
   - Correct:
     - the right hand stays on the grip, the arm visibly bent, never locked straight;
     - the left hand steadies under the fore-end around level aim and lets go smoothly at steep aims (within about 5° of travel), resting at the side;
     - no forearm passes through the gun, the chest or the other arm.
   - Wrong: the right hand floating off the grip; the left hand jumping between gun and side; an elbow bent backwards; a forearm through the gun or the helmet.
   - Over-corrected: the gun pulled so close that it covers the face or the crosshair in first person.
2. First person at level aim: the gun's position on screen changed slightly (the mounts moved). Check that it still reads as held at the hip-to-chest line, not shoved into the camera.
3. Fire each gun at level aim. Shots still leave the muzzle (the sim moved with the mount).

## Sequencing

1. **Seams (green, no behaviour change).** `detail::skeletonWithArms`, `settledHoldArms` (today's snap still in place), `humanArmPoses` routed through it; their tests.
2. **Eased steady (green; presentation only).** `k_steady_release_band`, `steadyWeight`, `steadyMargin`, the rule in `settledHoldArms`, the Doxygen rewrite; their tests.
3. **Model (green).**
   - `:held_arm_model` with `drivenMotionSet` (moved; `body_no_clip_test` calls it), `heldCases`, `heldArmReport`, `heldArmReportFor`, `k_hold_reach_fraction`.
   - Consistency (A3), the hand-made breaks, and a `[measured]` test logging the current rows' violation counts per kind.
   - BUILD: `:held_arm_model` deps `:human_arm`, `:skeleton`, `:body_overlap`, `:body_motion_drive`, `:joint_limits`, `:weapon`, `:arm_layout` (for `k_arm_layout_pitches`), `//src/unbound/physics:types`, modelling; the tests take `:joint_limit_tables` as `data`.
4. **Search stage (green).** `searchHeldMounts`, `--hands`, the library test (light). Run all three suits with `--verbose`; save the outputs in the run log.
5. **Rows (green; sim change).** Paste the mounts, then update the hash in its own commit (Design §5) and rewrite mount-value tests to relations.
6. **Assertions and report (green).** A4 and A5 as assertions, the report test (§6), the smoke test, A7's ISSUES closure list for the write-back.
7. **Pictures.** The two scripts at 1280×720 for the art critic.

The plan cannot run in parallel with any plan touching `unbound/modelling/suit/`, `src/unbound/physics/weapon_pose.hpp`, `src/unbound/animation/{human_arm_pose,skeleton_pose,body_no_clip_test,joint_*}` or `tools/arm_layout`. It runs after PLAN-joint-limits-roll; 5b runs after it.

Stop conditions (stop, commit the WIP on the branch, report to the orchestrator, who forwards it to the developer):
- (1) The best mounts leave `k_search` violations on some suit. Paste them anyway, mark A4 as measured for that suit, and report the `--verbose` list grouped by (carrier, kind, weapon, pitch range). Say whether they are all `k_limb` hand-hand cases on the impalers, all laser rows, or all at |pitch| >= 85°. Each of those has a separate fix the developer chooses: the steady placement, the laser reach, or a steep-aim exemption.
- (2) `k_search` is clean but `k_full` is not. Report the families and labels; the motion families may need their own mount margin.
- (3) The growth relation blocks the light, medium or heavy from a clean result that the relation-free descent finds. Report both results.
- (4) Any test outside the families of this plan fails: sim other than the mount values and the hash, net, replay, the body-motion promises, the joint-limit tests, or the steps 1 to 4 assertions.

## Out of scope / follow-ups

- 5b PLAN-carrier-pairs (name tentative): the pairs' roots, segment count, thin eccentric links, stow and hand-over reach, searched.
- 5c PLAN-weapon-handover (name tentative): the switch motion of the gun, the pairs and both human arms. No clip, within limits; the R5 evenness rule at 150 ms; reload and melee arm motion brought under the same predicates, using this plan's report.
- If stop (1) names the impalers' hand-hand overlap: a steady placement rule for spine-gripped guns.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source:
  - developer: 150 ms kept (D-5-2), the test-time-only rule (D-5-3);
  - inherited: 19/20 (`k_steady_reach_fraction`), 49/50 laser, the 37 pitches, the 2 mm lattice, the driven set, the search moves and the growth relation;
  - engineering: the 50 mm band, 5 mm capsule samples, the 25 mm palm-step bound, the break offsets.
- [x] No new dependency edge violates MAP.md: `animation:held_arm_model` depends only on `animation` targets, `physics:types` and modelling. `tools/arm_layout` → `animation:held_arm_model` (tools may depend on libraries). There is no cycle, because nothing in animation depends on `:held_arm_model`.
- [x] Simulation invariants hold: `stepWorld` changes only in the two mount values; one hash commit; no runtime table or collision check (D-5-3).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
