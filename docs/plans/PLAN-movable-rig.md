# PLAN-movable-rig: every pose follows a body that can lean, bend and turn its head

Status: ready (start only after PLAN-robot-grippers is merged; it touches every pose header the earlier plans of the series changed)
High pair: yes (about ninety places use the upright heading frame directly; each must be classified as body-attached or world-referenced, and a wrong class only shows once the body moves)
Backlog source: none. The developer decided on 2026-09-30 that the planning conversation is the draft. His words, quoted:
- "we shall add better looking-animations (looking straight up and down ..., walking, ski-crouch, jet-lean, ski-attached to surface (walls etc.)"
- "leave all visual bonus (how does the gun come from a to b, how does a reload look like or a throw-charging animation...) into a separate animation library. Animations could be disabled for weaker pcs."
- Body drift, asked and answered 2026-09-30: "Small, presentation only": "Jet lean pivots at the shoulder line, so head and shoulders stay put and the legs trail behind. Ski crouch lowers the shoulders by at most about 8 % of the suit height ... the arms absorb the difference. No simulation change."
Concept sources: none read or changed.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask.

## Goal

Every presentation pose takes a `BodyMotion` (a lean of the whole body about the shoulder point, a bend of the torso, a pitch of the head) and follows it: the pack, its thrusters, the stowed guns, the carrier arms and the utility arm move with the chest, the hip swing keys with the pelvis, the head with the neck, while everything the simulation fixes (the held gun, the muzzle, the throw point) stays where the simulation puts it.
Today all of that is placed straight from the upright heading, so the body cannot move without leaving its equipment behind.
Every caller passes the zero motion in this plan, so nothing looks different; the next plan drives the motion from the player's state.

## Scope

- In:
  - `src/unbound/animation/skeleton_frame.hpp` (`:skeleton_frame`): `BoneFrame`, `SkeletonPose`, `bonePoint`, `restSkeletonPose`, moved out of `skeleton_pose.hpp`, plus `boneDirection` and `restPointOn`.
  - `src/unbound/animation/body_motion.hpp` (`:body_motion`): `BodyMotion`, `torsoSkeletonPose`.
  - A trailing `BodyMotion const& motion = {}` parameter on every public pose function listed under "Design", each following the frame its table row names.
  - `render/entity_effects.cpp` thruster placement through the torso skeleton.
- Out (non-goals and follow-ups):
  - No caller passes a non-zero motion. No `FrameScene` field, no per-agent memory, no state-driven motion, no leg bending, no vertical drop: the next plan (PLAN-body-motion).
  - No reach or clearance promise under a non-zero motion. Existing promises are stated for the zero motion.
  - Nothing in `physics/` or `unbound/modelling/` changes.
  - `bodyPartPoses(state, aim_dir)` (the static upright body) keeps its signature and meaning.

## Current state

- `physics/weapon_pose.hpp`: `detail::headingBasis(aim_dir)` (`right`, `horizontal`, world up).
- `animation/body_frame.hpp`: `detail::bodyPoint(state, heading, offset)`, "the body frame's one mapping to world space".
- `animation/skeleton_pose.hpp` (PLAN-skeleton-joint-tree, PLAN-human-hands): `BoneFrame`, `SkeletonPose`, `bonePoint`, `restSkeletonPose`, `posedSkeleton`.
- Body-attached placement through the heading frame, by file: `arm_rig.hpp` (keyframe directions to world, `armForward`, `blendArmJoints`' hint, `weaponArmRoot`, `hangingWeaponPose`, `weaponArmPose`), `arm_pose.hpp` (`armPose`'s root and keyframes), `handover_pose.hpp` (`swingKeyframe`, `unequipSwingPose`), `carrier_arm_pose.cpp` (roots, waypoints, folds, stand-off directions, the torso boxes it avoids), `weapon_motion.hpp` (`idleWeaponPose`, `weaponBoxPoses`, the large draw bow), `human_arm_pose.hpp` (shoulders, the ready pose, elbow hints, `meleeHandPoint`'s shoulder), `render/entity_effects.cpp` (thruster bodies and flames, line 218).
- World-referenced placement that happens to use the same heading: `firingWeaponPose` and everything built on it, `throwOrigin`, `armWeaponBoxPose`'s roll, `flagPullInGrip` (a path around the capsule), `heldPlaceablePose` (the sight line from the eye), `heldFlagPose`'s bar axis, the forearm rests' outward direction, the melee blade.
- STATUS.md sections "PLAN-suit-body-model", "PLAN-weapon-carrier-arms", "PLAN-weapon-stow-and-equip", "PLAN-utility-arm-rig".

## Design

### BodyMotion

Plain data, four angles in radians, zero by default:

| Field | Meaning |
|---|---|
| `root_pitch` | the whole body turned about the shoulder point around its `right` axis; positive leans forward (head forward, feet back) |
| `root_roll` | the whole body turned about the shoulder point around its `forward` axis, after the pitch; positive leans right (head right, feet left) |
| `torso_pitch` | the chest, and everything on it, turned about the chest joint around the body's `right` axis; positive bends forward |
| `head_pitch` | the head turned about the head joint around the chest's `right` axis; positive looks up |

The shoulder point is `feet + (0, 0, shoulder_up)`: the point on the capsule axis the simulation's firing points turn about. It does not move under a root lean, so the shoulders stay on the simulation's pivot.

A pitch by angle `p` about `right` maps `forward` to `forward cos p - up sin p` and `up` to `up cos p + forward sin p`. A roll by `q` about `forward` maps `up` to `up cos q + right sin q` and `right` to `right cos q - up sin q`. `head_pitch` applies the pitch formula with `p = -head_pitch`.

### Torso skeleton

`torsoSkeletonPose(state, aim_dir, motion)`, with `R = restSkeletonPose(state, aim_dir)`, `j` the suit's rest joints and `P0` the shoulder point:

1. Root transform `T`: the pitch by `root_pitch` about `R`'s `right`, then the roll by `root_roll` about the pitched `forward`, both about `P0`.
2. `k_pelvis`, `k_abdomen` and the six leg bones: `R`'s frames under `T`.
3. `k_chest`: origin `T` of `R.chest.origin`; axes `T`'s axes pitched by `torso_pitch` about `T`'s `right`.
4. `k_neck` and the six arm bones: rigid with the chest (origin `chest.origin + chest axes applied to (j[bone] - j[k_chest])`, the chest's axes). The arms are the ready pose carried by the chest.
5. `k_head`: origin rigid with the chest; axes the chest's pitched by `-head_pitch` about the chest's `right`.

With the zero motion the result is `R` exactly.

### Which frame each thing follows

`restPointOn(suit, torso, bone, o)` places a rest body-frame offset `o` rigidly with `bone`: `bonePoint(torso.bones[bone], o - j[bone])`. `boneDirection(frame, d)` turns a body-frame direction `d = (right, forward, up)` into world space with `frame`'s axes.

| Thing | Follows | Replaces |
|---|---|---|
| utility arm root; large arm root; carrier pair roots | chest (`restPointOn(.., k_chest, root)`) | `bodyPoint(state, heading, root)` |
| arm keyframe directions (`armKeyframeDirections` to world), `armForward`, the slerp hint of `blendArmJoints` | chest axes | `heading.right`, `heading.horizontal`, world up |
| `hangingWeaponPose`, the weapon-arm idle keyframe | chest | heading, world up |
| carrier waypoint `joint[1]`, the folded zigzag, the 24 stand-off directions, the "within the pack's width" measure | chest axes and chest-placed points | heading, world up, `feet` |
| the chest, abdomen and backpack boxes a carrier arm avoids | the posed parts of `bodyPartPosesOn(state, torso)` | `bodyPoint` with heading axes |
| `swingKeyframe` `k_stow`, `k_hand_over`, `k_hand_back` | chest | `bodyPoint`, heading axes, world up |
| `swingKeyframe` `k_hip_down`, `k_hip_up` (the swing anchor beside the hip) | pelvis | the same |
| `idleWeaponPose` small, medium, large rests | chest (through `swingKeyframe` and `hangingWeaponPose`) | |
| the large draw bow's direction | chest axes | heading, world up |
| human shoulders, ready elbow and wrist; elbow bend hints (`right - up`, `-right - up`); the fallback side of `levelUp`; `meleeHandPoint`'s left shoulder | the torso skeleton's arm bones and chest axes | `bodyPoint`, heading, world up |
| body parts | their bones (`bodyPartPosesOn(state, posedSkeleton(..., motion))`) | |
| hands, the wrist laser box, grippers | follow from the arm poses above | |
| back-row and shoulder thrusters, their flames' origins | chest | `bodyPoint` in `entity_effects.cpp` |
| boot thrusters | their side's shin bone | the same |
| `firingWeaponPose`, `heldWeaponPose`, `muzzlePoint`, `grappleMuzzlePoint`, `throwOrigin`, every grip point on a held gun, the laser target, `armWeaponBoxPose`'s roll, the throw's release reach and follow-through, flag reach targets, `flagPullInGrip`, `heldPlaceablePose`, `heldFlagPose`'s pole and bar, the forearm rests' outward rule, the melee blade, flame directions | the world and the simulation, unchanged | nothing |

A switch blends a body-attached key with a world-referenced pose (a stow to the firing pose, the idle arm to the release reach); each end is computed in its own frame and the blend is unchanged.

### Signatures

Each of these gains `BodyMotion const& motion = {}` as its last parameter and forwards it to everything it calls:
`posedSkeleton`, `posedBodyPartPoses`, `humanArmPoses`, `meleeHandPoint`, `wristLaserBox`, `wristLaserPoint`, `humanHandPoses`, `armPose`, `heldThrowableCenter`, `heldPlaceablePose`, `heldDeployableState`, `heldFlagPose`, `armWeaponBoxPose`, `weaponArmRoot`, `hangingWeaponPose`, `weaponArmPose`, `weaponArmPoseAt`, `swingKeyframe`, `unequipSwingPose`, `idleWeaponPose`, `weaponBoxPoses`, `pistolMagazinePose`, `carrierArmPoses`, `utilityGripperPose`, `carrierGripperPoses`.

Helpers that take an `aim_frame` only to derive the heading for a body-attached direction (`armForward`, `blendArmJoints` and the like in `arm_rig.hpp`) take the chest `BoneFrame` instead; their Doxygen says "the chest frame" where it said "the heading".

`bodyPartPoses(state, aim_dir)`, `restSkeletonPose`, `bodyPartPosesOn`, `handPose`, `gripperPose`, `fistGripPoint`, `gripPalmPoint`, `leftSteadyPoint`, `triggerGripPoint` and everything in `physics/` keep their signatures.

Every changed function's Doxygen gains two sentences: "`motion`: the body's motion; body-attached points and directions follow `torsoSkeletonPose(state, aim.frame, motion)` (chest, or pelvis for the hip keys), world-referenced ones do not." and "With the zero motion the result is what the function returned before this parameter existed; every reach and clearance statement above is for the zero motion."

### Files and dependency direction

```
:body_frame <- :skeleton_frame <- :body_motion <- :arm_rig, :handover, :human_arm, :weapon, :pose, :carrier_arm
:human_arm <- :skeleton (posedSkeleton) <- :body, :hand
```

- New `skeleton_frame.hpp`, target `:skeleton_frame` (deps `:body_frame`, `//src/unbound/core`, `//src/unbound/physics:types`, `//unbound/modelling:suit`, `//unbound/modelling:frame_offset`). `skeleton_pose.hpp` includes it and keeps `posedSkeleton`.
- New `body_motion.hpp`, target `:body_motion` (deps `:skeleton_frame`, core, `physics:types`, `//unbound/modelling:suit`). It includes no other animation header.
- `:human_arm` gains the dep `:body_motion` and still must not include `body_pose.hpp`, `weapon_motion.hpp` or `skeleton_pose.hpp`.
- `render:entity_effects` reads `:body_motion` (edge `render:entity_effects -> animation` exists).
- No new package edge. No thread, config, binding, wire or map change.

### Numbers

| Value | Where | Source |
|---|---|---|
| `1e-6` mm, `1e-9` | the zero-motion equality tolerance for points and axes | engineering: the same points are summed in a different order |

### Public API sketch

```cpp
// src/unbound/animation/skeleton_frame.hpp  (BoneFrame, SkeletonPose, bonePoint, restSkeletonPose
// move here unchanged; two additions)

/// \brief The world direction of `d`, a direction in a bone's own axes `(right, forward, up)`:
///   `frame.right * d.x + frame.forward * d.y + frame.up * d.z`. Unit when `d` is unit and `frame`
///   orthonormal.
[[nodiscard]] inline Vec3<double> boneDirection(BoneFrame const& frame, Vec3<double> const& d);

/// \brief Where the rest body-frame point `offset` is when it moves rigidly with `bone` of
///   `pose`: `bonePoint(pose.bones[bone], offset - suitSkeleton(suit).joint[bone])` (componentwise
///   difference).
/// \pre `suit` valid; `bone != Bone::k_count`.
/// \detail For `pose == restSkeletonPose(state, aim_dir)` of a `state` with that suit this is
///   `detail::bodyPoint(state, detail::headingBasis(aim_dir), offset)` within 1e-6 mm.
[[nodiscard]] inline Vec3<Length> restPointOn(suit::SuitType suit, SkeletonPose const& pose,
                                              Bone bone, FrameOffsetMm offset);
```

```cpp
// src/unbound/animation/body_motion.hpp

/// \brief How the body is moved out of its upright rest pose, in radians; all zero at rest.
///   `root_pitch`: the whole body about the shoulder point (the capsule axis at `shoulder_up`)
///   around its `right` axis, positive leaning forward. `root_roll`: the whole body about the
///   shoulder point around its pitched `forward` axis, positive leaning right. `torso_pitch`: the
///   chest and everything on it about the chest joint around the body's `right` axis, positive
///   bending forward. `head_pitch`: the head about the head joint around the chest's `right`
///   axis, positive looking up.
struct BodyMotion {
    double root_pitch = 0.0;
    double root_roll = 0.0;
    double torso_pitch = 0.0;
    double head_pitch = 0.0;
    constexpr bool operator==(BodyMotion const&) const = default;
};

/// \brief `state`'s skeleton facing the heading of `aim_dir` and moved by `motion`, the arms in
///   the ready pose carried by the chest.
/// \pre `aim_dir` unit; `state.suit_type` valid; every field of `motion` finite.
/// \detail With `R = restSkeletonPose(state, aim_dir)`, `j = suitSkeleton(suit).joint`, `P0 =
///   state.body.position + (0, 0, shoulder_up)`. A pitch by `p` about `right` maps `forward` to
///   `forward cos p - up sin p` and `up` to `up cos p + forward sin p`; a roll by `q` about
///   `forward` maps `up` to `up cos q + right sin q` and `right` to `right cos q - up sin q`.
///   - Root transform `T`: the pitch by `root_pitch` of `R`'s axes, then the roll by `root_roll`
///     about the pitched `forward`; a point `x` goes to `P0 + T(x - P0)`.
///   - `k_pelvis`, `k_abdomen`, thighs, shins, feet: `R`'s origin under `T`, axes `T`'s.
///   - `k_chest`: origin `R.chest.origin` under `T`; axes `T`'s pitched by `torso_pitch` about
///     `T`'s `right`.
///   - `k_neck`, upper arms, forearms, hands: origin `chest.origin + boneDirection(chest, j[bone]
///     - j[k_chest])` (as lengths), the chest's axes.
///   - `k_head`: origin likewise; axes the chest's pitched by `-head_pitch` about the chest's
///     `right`.
///   Consequences: every frame is orthonormal and right-handed; the distance between a bone's
///   origin and its parent's equals the rest distance; `P0` is fixed under the root transform
///   (the point rigid with the pelvis that rests on `P0` stays on `P0`); `torso_pitch` moves only
///   the chest, neck, head and arm bones; `head_pitch` changes only the head's axes;
///   `BodyMotion{}` gives exactly `R`. Translation and heading covariance as `restSkeletonPose`.
///   Pure.
[[nodiscard]] inline SkeletonPose torsoSkeletonPose(PlayerState const& state,
                                                    Vec3<double> const& aim_dir,
                                                    BodyMotion const& motion);
```

`posedSkeleton(state, aim, now, motion = {})`: its `\detail` reads `torsoSkeletonPose(state, aim.frame, motion)` wherever it read `restSkeletonPose(state, aim.frame)`; the arm rules are unchanged.

The relations the changed functions' Doxygen must carry, which the tester reads (each is a sentence in the named function's `\detail`). `C(x)` is the rigid map that takes the rest chest frame to the posed one: `C(x) = T.chest.origin + boneDirection(T.chest, inverse of R.chest applied to (x - R.chest.origin))` with `T = torsoSkeletonPose(state, aim.frame, motion)`, `R` the rest pose; `V` likewise for the pelvis.

- `weaponBoxPoses`, `idleWeaponPose`: for a settled state (no switch in progress), the box of every pair-carried or large-carried slot that is not the current slot is `C` of its zero-motion box (centre and axes); the current slot's held box is unchanged by `motion`.
- `swingKeyframe`: `k_stow`, `k_hand_over` and `k_hand_back` are `C` of their zero-motion boxes; `k_hip_down` and `k_hip_up` are `V` of theirs.
- `carrierArmPoses`: `joint[0]` and `joint[1]` of every arm, and every joint of a folded member, are `C` of their zero-motion points; a holding member's effector is on its target within `k_arm_chain_target_tolerance_mm` whenever it was at zero motion and the target is still within `4L` of `joint[1]`.
- `armPose`: in the idle phase with nothing reached for, every joint is `C` of its zero-motion point; at `k_return` progress 0 the hand is on `throwOrigin` for every `motion` whose root is within reach (`|throwOrigin - C(root)| <= l1 + l2 + l3`).
- `humanArmPoses`: the shoulders are the torso skeleton's upper-arm origins; a `k_ready` arm is the torso skeleton's arm bones; every palm target on a held gun and the laser wrist target are unchanged by `motion`.
- `posedBodyPartPoses`: every non-arm part is `bodyPartPosesOn(state, torsoSkeletonPose(...))`'s.
- `hangingWeaponPose`, `weaponArmRoot`: `C` of their zero-motion results.
- `heldFlagPose`, `heldPlaceablePose`, `armWeaponBoxPose`: differ from their zero-motion results only through the arm joints they read.

## Acceptance criteria

Each holds for the light, the medium and the heavy suit.

1. With `BodyMotion{}` (and with the parameter omitted) every listed function returns what it returned before, points within 1e-6 mm and axes within 1e-9: the whole existing suite passes with no expectation edited.
2. `torsoSkeletonPose` satisfies its documented consequences.
3. For a settled default loadout and each of four motions (only `root_pitch`, only `root_roll`, only `torso_pitch`, all three together, each of magnitude 0.3 rad), the relations of the list above hold.
4. `head_pitch` moves the head and visor parts and nothing else.
5. The current slot's held gun box, `muzzlePoint`, `throwOrigin` and `grappleMuzzlePoint` do not depend on `motion`.
6. With `torso_pitch` alone, the pelvis, abdomen, leg parts, boot thrusters and the hip swing keys stay where they are; with `root_pitch` alone they move.
7. No call site outside tests passes a non-zero motion; both renderers' pictures are unchanged.
8. `grep -rn "bodyPoint(" src/unbound/animation src/unbound/render` finds it only in `body_frame.hpp`, `skeleton_frame.hpp` and the world-referenced uses named in the last table row.
9. Nothing under `src/unbound/physics/` or `unbound/` is modified; `bazel build //...`, `tools/run_tests.sh`, `scripts/dependency-graph.sh --check` pass; no edge line is added to `scripts/dependency_rules.txt`.

## Test contract

- `boneDirection`, `restPointOn` (`//src/unbound/animation:skeleton_frame_test`): the formulas; `restPointOn` on the rest pose equals `bodyPoint`; on a pose with one bone moved, only points on that bone move, rigidly.
- `torsoSkeletonPose` (`//src/unbound/animation:body_motion_test`), per suit:
  - zero motion equals `restSkeletonPose` exactly;
  - each field alone at a positive and a negative value: the documented direction of motion (forward lean moves the head origin forward and the feet origins back; right roll moves the head right; forward bend moves the neck forward and leaves the pelvis; looking up tilts the head's `forward` up);
  - orthonormal right-handed frames; parent-child joint distances equal the rest distances;
  - the shoulder point is fixed under the root transform;
  - which bones each field moves;
  - translation and heading covariance.
  - A non-finite field is undefined, not tested.
- The relations list, one test per sentence, per suit, for the four motions of criterion 3. `C` and `V` are built in the test from `torsoSkeletonPose` and `restSkeletonPose`.
- Zero-motion identity: the existing suites are the contract and are not edited, apart from helper calls whose signature changed from `aim_frame` to a chest frame (the coder lists each).
- Thruster placement (`render/entity_effects_test.cc` if it covers thrusters, else no new render test): not contract-tested here; criterion 7 covers it by pictures.
- Smoke scenario: for each suit a world from `testing/map_fixtures.hpp`, one agent with its default loadout stepped through `stepWorld` for a weapon switch and a grenade throw; at every tick the poses are computed twice, with the zero motion and with a fixed non-zero motion; the held gun box and the muzzle are equal in both, every box and joint is finite and every box orthonormal in both.
- Must not be tested: reach or clearance under a non-zero motion; the 0.3 rad as anything but a test input; picture content.

## Playtest steps

1. `./play`, each suit, third and first person: stand, turn, switch through every slot, throw, carry a flag, reload, jet. Everything looks and moves exactly as before the merge.
   - Wrong: any attachment (thruster, stowed gun, carrier arm, utility arm) displaced, doubled or lagging.

No art-critic round: the plan changes nothing a screenshot shows.

## Sequencing

Each step builds and passes `tools/run_tests.sh` and is one commit.

1. `skeleton_frame.hpp` (move plus `boneDirection`, `restPointOn`), target, tests.
2. `body_motion.hpp`, target, tests.
3. `arm_rig.hpp` helpers on a chest frame; `human_arm_pose.hpp`; `posedSkeleton`, `posedBodyPartPoses`, hands.
4. `handover_pose.hpp`, `weapon_motion.hpp`.
5. `arm_pose.hpp`, `flag_pose.hpp`, `carrier_arm_pose.*`, grippers.
6. Thrusters in `render/entity_effects.cpp`.
7. The relation tests; criterion 8's grep; gates; before and after pictures.

Steps 3 to 5 each leave callers on the default argument, so the tree builds between them.
Not parallel with any plan that edits a header under `src/unbound/animation/`.

Orchestrator write-back: MAP.md (`animation`: `:skeleton_frame`, `:body_motion`, the target chain), STATUS.md.

## Out of scope / follow-ups

- PLAN-body-motion, next: a per-agent `BodyMotion` in `FrameScene` driven by state (the head following the look, a torso lean with the look, jet lean, ski crouch with bent knees and a vertical drop), its smoothing memory, the option to switch it off, and the reach and clearance promises under motion.
- Walking and surface attachment after that.
- Death debris (the detached limbs start from `posedBodyPartPoses` with the motion of the moment).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle (`:body_motion` includes no other animation header but `:skeleton_frame`; `:human_arm` does not include `skeleton_pose.hpp`).
- [x] Simulation invariants in GUIDELINES.md hold (no simulation code changes).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
