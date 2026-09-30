# PLAN-human-proportions: human-proportioned suit bodies inside the unchanged hit capsules

Status: in-progress (STOPPED 2026-09-30 at the plan's fallback 5, waiting for a developer/planner decision: the table makes four relation tests fail that no allowed input fixes, see ISSUES "Human-proportions stopped" and run log 2026-09-30-body-series O3; branch `worktree-agent-a0c7d67d8049370cd` kept with one red WIP commit `63b825a`. Before the stop: ready, start only after PLAN-skeleton-joint-tree is merged; paths below are post-merge)
High pair: yes (the work is a constrained value search against about a dozen relation tests; a wrong shortcut is loosening a rule, which the reviewer must catch)
Backlog source: none. The developer decided on 2026-09-30 that the planning conversation is the draft. His words, quoted:
- "This is primarily a physics/netcode playground project, but the box-based approximations are rather off-putting to look at for the "first time viewer""
- "AFTER the basic animations and basic proportions are less comic, we shall add the meshes"
- "the light version is basically just the undersuit (with a bit less bulky person in) ... the heavy version adds the additional ring of tank armor plates together with scaling due to a very large and bulky pilot and larger equipment (backpack etc. are all larger)"
- "old replays may break, we will add versioning info once the first release happend"
- Capsule, asked and answered 2026-09-30: "Keep capsule, narrow body".
- Proportions, asked and answered 2026-09-30: "Human frame, pack kept", with the table reproduced under "Numbers".
Concept sources: `csvs/unbound - numbers - armors.csv` row "heigth [m]" `1.8, 2, 2.2` (the suit heights the proportions are ratios of); `csvs/unbound - armors - public summary.csv` row "differences": "silhouette of light/medium/heavy armor is distinct, notable difference in size"; `docs/art/deep-core-armor-design-language.md` section 1 "no superhero proportions" and section 4 "the Heavy is only about 10% taller. Its bulk has to come from shape rather than height."
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask.

## Goal

The three suit bodies get the proportions of a person of 1.8, 2.0 and 2.2 m: shoulders and hips at human width, limbs at human length, thinner limbs on the medium and the heavy.
Today the medium and the heavy are stretched sideways to fill their hit capsules (shoulders 0.85 m and 1.2 m across), which is what makes the box figures read as comic to a first-time viewer.
The hit capsules, the suit heights, the eye heights and the backpacks do not change, so movement and hit detection play exactly as before.

## Scope

- In:
  - New values in `k_suit_geometry_inputs[*].body_proportions` (`unbound/modelling/suit/suit_geometry.hpp`), per the table below.
  - New `firing[k_left_shoulder]` inputs, which follow the large arm's root.
  - Re-solved `carrier_segment_lengths` and `idle_tilt_back`, by their documented rules.
  - Proportion relations added to the per-row `static_assert`s and documented on `k_suit_geometries`.
  - The Doxygen "Sources" paragraph of `k_suit_geometries` rewritten for the new values.
- Out (non-goals and follow-ups):
  - The suit table in `unbound/common/suit/suits.hpp` (height, capsule radius, mass) is not touched. The body may be narrower than the capsule (developer decision).
  - `eye_height`, `head_radius`, `neck_radius`, `shoulder_up`, `ankle_up`, `foot_half`, `foot_forward`, `backpack_half`, `backpack_bottom_half_right` and `flames` keep their values on every suit.
  - `firing[k_hand]`, `firing[k_right_shoulder]` and `firing[k_sidearm]` keep their values (see "Design").
  - `k_utility_arm_segment_lengths`, `k_utility_arm_segment_radius`, `k_arm_release_offset` and every keyframe angle in `animation/` keep their values.
  - No new function, type, bone or body part. No hands (next plan). No animation.
  - No rule is loosened to make a value fit. If a rule cannot be met, the coder stops and reports (see "Fallbacks").

## Current state

- `unbound/modelling/suit/suit_geometry.hpp`: `k_suit_geometry_inputs` (literal inputs per suit), `makeSuitGeometry` (derives thrusters, arm root, throw offset, carriers, hand-over and swing anchors, body, skeleton), `detail::suitGeometryRowHolds` / `detail::bodyHolds` (the `static_assert`ed invariants), and the long `\detail` on `k_suit_geometries` that gives the source of every number.
- `unbound/modelling/suit/body_proportions.hpp` (since PLAN-skeleton-joint-tree): `BodyProportions`, `bodyLandmarks`.
- Values derived from the proportions by code, which follow automatically: the 26 body parts, the 17 skeleton joints, thruster centres, the utility arm root (`derivedArmRoot`), the throw offset (`derivedThrowOffset`), the carrier roots (`derivedCarrierArms`), the hand-over anchor (`derivedHandover`), the swing anchor (`derivedSwing`), the carrier radii (`arm_radius / 4`, `arm_radius * 3 / 10`), the hand radius (`arm_radius * 6 / 5`).
- Values that are literal inputs chosen by a documented rule, each guarded by a relation test:
  - `carrier_segment_lengths` (rule on `k_suit_geometries`; `animation/carrier_arm_pose_test.cc` `CarrierArmReachTest.EveryRestAndSwingKeyTargetOfTheReachSetIsHeldWithinNineTenthsOfFourL` and `.EveryPairLengthIsTheSmallestMultipleOfTenThatHoldsTheRule`).
  - `idle_tilt_back` (rule on `ArmGeometry`; `animation/weapon_clearance_test.cc` `TiltBackClearanceTest.*`, including `FiveDegreesLessTiltBreaksTheRule`).
  - `firing[k_left_shoulder]` (construction on `k_suit_geometries`; `CarrierLargeArmTest.TheHeavysLargeArmIsOnTheTriggerInTheDocumentedPitchRanges`, `LargeDrawClearanceTest.EveryLargeWeaponsDrawKeepsTwentyMmFromTheHead`).
- Other relation tests the new bodies must pass unchanged: `HumanArmReachTest.*`, `FiringWeaponPoseClearanceTest.*`, `CarrierRestClearanceTest.*`, `CarrierArmClearanceTest.*`, `SuitBodyTest.*`, `SuitAttachmentTest.*`, `WristLaserBoxTest.*`.
- The simulation reads from this table: `firingOffset` (every mount), `body_proportions.shoulder_up` (the shoulder line in `firingPoint`), `eye_height`. `shoulder_up`, `eye_height` and three of the five mounts do not change; the throw point and the large-carrier muzzle move.
- STATUS.md sections "PLAN-suit-body-model", "PLAN-suit-pack-and-arms", "PLAN-weapon-stow-and-equip". ISSUES.md "Weapon-presentation leftovers" (h) "the heavy's back is a pile of coloured boxes in profile" is eased, not closed.

## Design

Only data changes, in one file, plus the relation asserts and the documentation.

### Numbers

Body proportions (mm). "was" is the value at `b3c0c3a`. Rows marked (approved) are the developer's table; the others are derived from it as stated.

| Field | Light was -> new | Medium was -> new | Heavy was -> new | Source |
|---|---|---|---|---|
| `shoulder_half_width` | 210 -> 200 | 330 -> 250 | 460 -> 310 | approved |
| `shoulder_joint_radius` | 60 -> 60 | 95 -> 80 | 140 -> 105 | approved |
| `upper_arm_length` | 300 -> 330 | 330 -> 365 | 360 -> 400 | approved (about 18.3 % of suit height) |
| `forearm_length` | 270 -> 265 | 300 -> 295 | 330 -> 325 | approved (about 14.7 %) |
| `arm_radius` | 50 -> 50 | 75 -> 65 | 105 -> 85 | approved |
| `chest_half.right` | 190 -> 180 | 300 -> 225 | 420 -> 280 | approved |
| `chest_half.forward` | 120 -> 120 | 180 -> 150 | 250 -> 190 | approved for medium and heavy; the light keeps 120 (approved 115 would put the utility arm root 165 mm behind the head centre and void the 5 mm margin that `k_utility_arm_segment_radius` documents) |
| `chest_half.up` | 170 -> 170 | 200 -> 185 | 230 -> 200 | derived: with `abdomen_half.up` it gives the approved hip height |
| `abdomen_half.right` | 150 -> 145 | 240 -> 180 | 340 -> 225 | derived: four fifths of the chest's, rounded to 5 |
| `abdomen_half.forward` | 100 -> 100 | 150 -> 125 | 210 -> 160 | derived: five sixths of the chest's, rounded to 5 |
| `abdomen_half.up` | 110 -> 110 | 130 -> 120 | 150 -> 135 | derived, see `chest_half.up` |
| `hip_half_width` | 110 -> 100 | 170 -> 125 | 240 -> 155 | approved |
| `hip_joint_radius` | 70 -> 70 | 100 -> 90 | 140 -> 115 | derived: `leg_radius + 5` |
| `knee_up` | 490 -> 510 | 520 -> 570 | 550 -> 625 | approved (about 28.4 %) |
| `leg_radius` | 65 -> 65 | 95 -> 85 | 130 -> 110 | approved |

Resulting landmarks: `hip_up` 940, 1040, 1140 (52 % of 1800, 2000, 2200; approved); breadth over the shoulder balls `2 * (shoulder_half_width + shoulder_joint_radius)` 520, 660, 830 against capsule diameters 600, 1000, 1400.

Every other `BodyProportions` field keeps its value (listed under "Scope").

Firing mounts (aim frame, origin at the eye):

| Mount | Light | Medium | Heavy | Source |
|---|---|---|---|---|
| `k_hand`, `k_right_shoulder`, `k_sidearm` | unchanged | unchanged | unchanged | they are points in front of the eye, not on the body; the developer-approved table of 2026-09-27 and PLAN-held-weapon-poses stand as long as the reach and clearance tests pass |
| `k_left_shoulder` | (-210, 400, 305) -> (-210, 400, 305) | (-270, 340, 255) -> (-270, 370, 270) | (-344, 270, 215) -> (-344, 330, 245) | the documented construction: the point is rigid to the large arm's root, and `k_weapon_fire`'s directions do not depend on the proportions, so it moves by the root's move: `forward` by `old chest_half.forward - new chest_half.forward` (0, 30, 60), `up` by the change of `chest_center_up` (0, 15, 30) |
| `k_throw` | derived | derived | derived | `derivedThrowOffset`, follows the utility arm root |

Re-solved inputs (no value is given here on purpose; the rule and its tests decide):

| Input | Rule (already documented in the header) | How to find it |
|---|---|---|
| `carrier_segment_lengths[0]`, `[1]` per suit | the smallest multiple of 10 mm above `backpack_half.forward + 2 * segment_radius` for which every target of the reach set lies within 9/10 of four segments; medium pair at least the small pair | start from today's value, lower by 10 while `CarrierArmReachTest.EveryRestAndSwingKeyTargetOfTheReachSetIsHeldWithinNineTenthsOfFourL` passes, raise by 10 while it fails; `EveryPairLengthIsTheSmallestMultipleOfTenThatHoldsTheRule` must pass at the end |
| `idle_tilt_back` per suit | the smallest multiple of 5 degrees in [0, 45] that satisfies clauses (a) to (c) on `ArmGeometry` | start at 0 and raise by 5 until every `TiltBackClearanceTest` passes; `FiveDegreesLessTiltBreaksTheRule` must pass at the end |

Proportion relations, new, `static_assert`ed per row in `detail::bodyHolds` and documented on `k_suit_geometries` (with `H = describe(type).height`, `R = describe(type).radius`, `L = bodyLandmarks(body_proportions)`):

| Relation | Source |
|---|---|
| `H / 2 <= L.hip_up` and `L.hip_up * 100 <= H * 54` | human hip height, about 52 % of stature |
| thigh `L.hip_up - knee_up` and shin `knee_up - ankle_up` differ by at most a tenth of the longer | human thigh and shin are about equal |
| `forearm_length < upper_arm_length` | human arm |
| `H * 30 <= (upper_arm_length + forearm_length) * 100 <= H * 36` | human shoulder-to-wrist length, about 33 % |
| `2 * (shoulder_half_width + shoulder_joint_radius) * 100 <= H * 40` | "no superhero proportions": widest today-approved value is the heavy's 37.7 % |
| `hip_half_width < shoulder_half_width`, `abdomen_half.right < chest_half.right < shoulder_half_width` | a torso that narrows to the waist inside the shoulders |
| `leg_radius <= hip_half_width` | the two thighs do not pass through each other |

Across rows, light to medium to heavy, each of `shoulder_half_width`, `hip_half_width`, `chest_half.right`, `chest_half.forward`, `upper_arm_length`, `forearm_length`, `arm_radius`, `leg_radius` is strictly increasing, except `chest_half.forward`, `arm_radius` and `leg_radius`, which are non-decreasing (csv "notable difference in size").

### Fallbacks

The rules are fixed; the inputs bend. When a relation test cannot be met with the table above, apply the first remedy that works, note it in the handover, and change nothing else:

1. `LargeDrawClearanceTest` or `CarrierLargeArmTest` fails on a suit: move that suit's `firing[k_left_shoulder].right` outward (more negative) in 1 mm steps, at most 5 mm (the trigger relation's width, as the heavy's existing 4 mm offset).
2. `HumanArmReachTest` fails for a mount: move that suit's `firing[k_hand]` or `firing[k_sidearm]` toward the right shoulder joint in 5 mm steps along the failing axis, keeping every `static_assert` on the firing table (signs, `|right| < R`, `sidearm.forward > hand.forward`, non-decreasing light to heavy).
3. No `idle_tilt_back` in [0, 45] satisfies the rule on a suit: stop. Report the suit, the clause and the clearance found at 45 degrees. Do not widen the range, shrink a margin or exempt a weapon.
4. A pair's segment length would have to exceed the suit's `upper_arm_length` to satisfy the reach rule (the design language calls these "small arms"; a segment longer than the pilot's upper arm is no longer one): stop and report likewise.
5. Any other failing relation test: stop and report. Do not edit a test's relation. A test that compares against a literal proportion or a literal firing coordinate is a tuning pin: replace the literal with the table read (`suitGeometry(t)`) or delete the test, and list it for the tester.

### What the simulation sees

- The throw origin (`throwOrigin`) moves with the utility arm root: forward by 0, 30 and 60 mm (the chest depth change) and up by 0, 15 and 30 mm on light, medium, heavy.
- Rounds of a large-carried weapon leave from the new `k_left_shoulder` point.
- Nothing else in `stepWorld` changes. `replay_test` replays within one build and must still pass. Recorded `.replay` files from before the merge diverge (accepted by the developer).
- No wire-format, map-format or config change.

### Public API sketch

No signature changes. One Doxygen block changes, on `k_suit_geometries`; its `\detail` gains this paragraph (the contract the tester reads) and its "Sources" paragraph is rewritten to the table above:

```cpp
/// ...
///   - Proportions (PLAN-human-proportions), with `H = describe(type).height`, `L =
///     bodyLandmarks(body_proportions)`: `H / 2 <= L.hip_up` and `100 * L.hip_up <= 54 * H`; the
///     thigh `L.hip_up - knee_up` and the shin `knee_up - ankle_up` differ by at most a tenth of
///     the longer; `forearm_length < upper_arm_length`; `30 * H <= 100 * (upper_arm_length +
///     forearm_length) <= 36 * H`; `100 * 2 * (shoulder_half_width + shoulder_joint_radius) <= 40
///     * H`; `hip_half_width < shoulder_half_width`; `abdomen_half.right < chest_half.right <
///     shoulder_half_width`; `leg_radius <= hip_half_width`.
///
///   Across rows, light to medium to heavy: `shoulder_half_width`, `hip_half_width`,
///   `chest_half.right`, `upper_arm_length` and `forearm_length` are strictly increasing;
///   `chest_half.forward`, `arm_radius` and `leg_radius` are non-decreasing.
///
///   The body may be narrower than the capsule: no relation ties a body width to
///   `describe(type).radius` from below.
inline constexpr std::array k_suit_geometries = ...;
```

The sentence on `k_utility_arm_segment_radius` ("its root is 170 mm behind the head centre") stays true because the light's chest depth is unchanged; the coder verifies it against `suitGeometry(k_light).arm.root.forward` and corrects the number if it is not.

## Acceptance criteria

Each holds for the light, the medium and the heavy suit.

1. `k_suit_geometry_inputs[t].body_proportions` equals the "new" column of the table, field by field; the fields listed as unchanged are unchanged.
2. `unbound/common/suit/suits.hpp` is not modified.
3. The new proportion relations are `static_assert`ed and the file compiles.
4. `firing[k_hand]`, `firing[k_right_shoulder]`, `firing[k_sidearm]` are unchanged, or changed only by fallback 2 with the change listed in the handover.
5. `firing[k_left_shoulder]` is the table's value, or differs only in `right` by at most 5 mm under fallback 1.
6. `CarrierArmReachTest.EveryPairLengthIsTheSmallestMultipleOfTenThatHoldsTheRule` and `TiltBackClearanceTest.FiveDegreesLessTiltBreaksTheRule` pass with their relations unedited.
7. Every test named under "Current state" passes with its relation unedited; `git diff` of those test files shows no changed tolerance, margin, range or exemption.
8. `bazel build //...`, `tools/run_tests.sh` and `scripts/dependency-graph.sh --check` pass.
9. No file outside `unbound/modelling/suit/suit_geometry.hpp`, its test, and tests that pinned a literal is modified.
10. Pictures: front, side and back of each suit standing with its default loadout, and one mid-switch frame per suit, at 1280x720 and 1920x1080, before and after. After: the shoulders are inside the capsule outline, no arm passes through the chest, no leg through the other leg, no stowed gun through the pack or the body, the hands reach the held gun's grip.

## Test contract

No new function. The tester works from the `k_suit_geometries` Doxygen.

- Proportion relations (`//unbound/modelling:suit_geometry_test`): one test per relation in the new paragraph, looping over all three suits and reading `suitGeometry(t)` and `suit::describe(t)`; one test for the across-row ordering. Boundaries are the documented inequalities themselves; no suit is expected to sit on one.
- Unchanged fields: a test may assert relations that survive (the head top within the height, the foot box on the ground, the pack behind the chest); these exist already.
- Derived attachments: the existing `Derived*Test` suites recompute from the formulas and stay valid.
- Smoke scenario: the existing `CarrierArmsSmokeTest.AMediumThrowsFromThrowOriginAndItsMediumPairHandsTheDiscLauncherOver`, `HeldWeaponPosesSmokeTest.AHeavysMediumOnTheLargeCarrierFiresFromTheLeftShoulderWithTheLaser` and `BodyPartPosesSmokeTest.BodyFollowsARunningAgentSteppedByStepWorld` run through `stepWorld` and must pass unmodified. The tester adds one light-suit smoke of the same shape if none exists (a light switches to its small-carried gun and fires; the round leaves from `muzzlePoint`, the right hand is on the grip).
- Must not be tested: any proportion, firing coordinate, pair length or tilt as a literal; the "was" values; how far the body is from the capsule surface; picture content.

## Playtest steps

1. `./play`, local game, third person (Z), each suit in turn with its default loadout.
   - Correct: a person-shaped figure; the heavy is clearly bulkier than the medium and the medium than the light, by limb thickness and pack, not by shoulder width alone. Arms hang beside the chest, hands near hip height.
   - Wrong: arms inside the chest, thighs merged, a gap between shoulder ball and chest, the pack floating behind the back.
   - Over-corrected: the heavy reads as a tall medium; at 50 m the three suits cannot be told apart by silhouette. Note it; the mesh plans add the armour bulk.
2. Switch through every slot on each suit and watch one full hand-over per carrier pair: the carrier arms reach the gun at every moment, the hand takes it without stretching past its reach.
3. Heavy with a large weapon: fire it; the round leaves from the muzzle and the weapon does not touch the head when drawn.
4. Throw a grenade on each suit: the round leaves from the utility arm's hand.
5. Duel a bot as heavy: hits beside the visible body, inside the capsule, still count. This is expected; judge whether it feels wrong and note the suit and distance.
6. First person, each suit: the forearm and hand sit on the gun; the viewmodel does not block more of the screen than before.

## Sequencing

1. Proportion table and the relation `static_assert`s. The build passes; relation tests in `animation/` may fail.
2. `firing[k_left_shoulder]` per the table.
3. Re-solve `carrier_segment_lengths`, then `idle_tilt_back` (the tilt rule reads the stows, which the pair lengths do not move, so the order is free; do lengths first because their test is faster).
4. Apply fallbacks where needed; replace or delete literal pins; rewrite the "Sources" paragraph with the final numbers.
5. `tools/run_tests.sh`, `scripts/dependency-graph.sh --check`, pictures.

Steps 1 to 3 are one commit if an intermediate state fails tests; the tree must be green at every commit.
Not parallel with any plan that edits `suit_geometry.hpp` or the `animation/` clearance tests.
The art critic judges criterion 10's pictures after the reviewer.

Orchestrator write-back: STATUS.md (new numbers), PLAYTEST.md (the six steps), ISSUES.md ("Weapon-presentation leftovers" (h) note), MAP.md unchanged.

## Out of scope / follow-ups

- Capsule radii against the visible body: its own plan once the meshes exist and the gap can be measured (developer, 2026-09-30).
- Hands with three finger groups and grippers on the robotic arms: next plan.
- The `k_sidearm` and `k_hand` mounts were tuned for the old arm lengths; if the hold looks cramped or over-stretched in the pictures, retune them with the developer.
- `neck_radius` and `head_radius` were left alone; the helmet is designed in the mesh plans.
- The light's approved chest depth of 115 was not applied (see the table); revisit together with the utility arm radius.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (no function is added; the changed Doxygen paragraph is given).
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle (one header's data changes).
- [x] Simulation invariants in GUIDELINES.md hold (integer table data; `stepWorld` stays pure and deterministic).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
