# PLAN-weapon-stow-and-equip: flat stows across the pack, hip swings on equip and unequip, the heavy weapon on a rail, a hanging utility arm with a tilting first segment, minimal carrier arms

Status: ready
High pair: yes (new keyframed swing paths through every pair-carried switch, a re-derived sim firing mount, three re-derived tuning rules, pose contracts with sweeps over suits, pitches and switch progress)
Backlog source: docs/backlog/fix-arms-part-deux.md:
> * main arm idle shall have the long segment hanging down, the degree of freedom for non-collision is the first segment, that may be tilted back, 45 deg should be enough, given that we do changes to the rest of the setup
> * weapon stow positions and animations
>   * the lightest slot is lowest on the backpack, smallest pair of arms (similar to today)
>   * the lightest weapon is stowed lying horizontally, with its up towards the back (i.e., weapons bottom lies on the backpack). Held front and aft by its arms, weapons front points left.
>   * the next larger weapon is stowed in the same manner, but above the smaller one put pointing right.
>   * the heavy weapon hangs down like the last arm segment of the utility arm
>   * animation does not yet have the circular motion I was asking for:
>   * smallest slot equip: left arm lets go, right arm swings the weapon around the right hip (weapon momentarily pointing downwards) and hands it to the real arms
>   * smallest slot de-equip: real arms let go (rotating its front to the left), weapon is grabbed by left back arm (at its front) and then brought back around the left hip (momentarily pointing up) into its idle position.
>   * medium slot does the same but in reverse order rotating around the other side.
>   * heavy slot assumes a rail attached to the weapons bottom.
>   * when moving from idle to fireing position, the arm only tilts up a bit while the gun moves forward on the mount. While idle, it is held at its front, while in fireing position, it is held where a normal arm would grip it (trigger position)
>   * re-evaluate with the new auxiliary arm setup how long they need to be, the minimum length necessary shall be used

Concept sources: `csvs/unbound - numbers - armors.csv` (capacities per suit: light side arm + small; medium + medium; heavy + large, through `suit::describe(t).capacity`); `csvs/unbound - gunplay.csv` "time-to-switch-weapons, really short" (the 150 ms `slot_switch_duration` every swing below fits into, unchanged).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Part 3 of the draft. Requires PLAN-suit-pack-and-arms and PLAN-weapon-models merged: it uses the thin pack's `backpack_rear`, the 200/200/400 arm and the class envelopes with their trigger boxes (`triggerGripPoint`). The draft's wrist-laser bullets are PLAN-wrist-laser (they need a wire change).

## Goal

The stowed guns lie flat across the back as part of the silhouette instead of standing up behind it. Switching reads as a motion: the carrier pair swings the gun around the hip into the hands and takes it back around the other hip. The heavy weapon slides on a rail from hanging to firing, held where a hand would hold it. The utility arm hangs straight down and makes room by tilting its first segment only. All of this happens inside the 150 ms switch, so PLAN-dev-time-scale's slow motion is how a human judges it.

## Scope

- In:
  1. Stow poses: the small carrier's gun lying across the lower pack pointing left, the medium carrier's gun across the upper pack pointing right, both bottom face on the pack.
  2. Carrier pairs hold the stowed gun front and aft; the equip and unequip swings for the small slot and their mirror for the medium slot, with which member holds which end in each phase.
  3. The hanging idle: utility arm segment 3 and a hanging arm-slot weapon straight down; segment 1 tilted back by a per-suit `idle_tilt_back` in [0, 45]°, replacing `idle_hang_back`.
  4. The heavy's large weapon: hangs muzzle up, gripped at the front of its bottom-face rail; slides to the trigger grip as it blends to the firing pose.
  5. The large firing mount (`firing[k_left_shoulder]`) re-derived so the large arm's fire keyframe holds the trigger (developer 2026-09-29); the right-shoulder mount keeps its value.
  6. Pair segment lengths re-derived to the minimum the new targets need (no 120 mm floor).
- Out (do not add):
  - The wrist laser (box, beam, arm pointing, wire): PLAN-wrist-laser.
  - Side arm and melee rests on the forearms: unchanged.
  - The arm-slot railgun's firing grip (the utility arm keeps `firingGripParameter`, today's nearest-point grip): the rail is the draft's heavy-slot rule only.
  - Changes to `slot_switch_duration`, the switch gate or any other sim timing.
  - Reload animations: PLAN-reload-and-flag-reach.

## Current state

- `src/unbound/pose/weapon_motion.hpp` `idleWeaponPose`: small/medium rests upright behind the pack (`forward` world up, top faces toward each other across the mirror plane, `rests.small/.medium` anchors on the mirror plane, `k_carrier_rest_top_gap`); large `hangingWeaponPose(state, aim, -1, half)`; forearm rests for side arm and melee. `weaponBoxPoses`: pair-carried current slot `blend(idle, H, 2t)` then `blend(H, held, 2t - 1)`; previous slot `blend(firing, H, 2t)` then `blend(H, idle, 2t - 1)`, with `H = handoverWeaponPose` (muzzle up beside the right flank at `suitGeometry.handover`). `weaponOpenFraction` folds pair-carried guns until `t > 1/2`.
- `src/unbound/pose/handover_pose.hpp`: `blendWeaponPose` (lerped centre, lerped and re-orthonormalised axes; `to`'s basis if an axis lerp degenerates), `handoverWeaponPose`.
- `src/unbound/pose/carrier_arm_pose.hpp/.cpp` `carrierArmPoses`: pair members fold or reach (`reachWithCandidates` over 24 stand-off hints, torso and rest-box clearance scoring); targets: left member the rear-face centre, right member the muzzle-end centre, while the pair holds the gun (rest; switch into `s` with `t <= 1/2`; switch away with `t >= 1/2`). Large arm: `weaponArmPose(state, aim, -1, B, g)` with `g` lerped from `-z` to `firingGripParameter`.
- `src/unbound/pose/arm_rig.hpp`: `armKeyframeDirections` (`k_idle`/`k_weapon_idle`: up, back, hang at `idle_hang_back` θ), `hangingWeaponPose` (forward down-and-back by θ, gripped at its rear end `g = -z`), `weaponArmPose(state, aim, side, box, g)`, `firingGripParameter`, `armGripPoint`.
- `unbound/modelling/suit/suit_geometry.hpp`: `ArmGeometry::idle_hang_back` and its rule; `CarrierRests`, `derivedCarrierRests`, `k_carrier_rest_gap`, `k_carrier_rest_top_gap`; `derivedHandover`; pair segment lengths by a reach rule with a 120 mm floor; static_asserts `firing[k_right_shoulder] == mirroredAcrossRight(firing[k_left_shoulder])` and "firing grows with suit" over hand, both shoulders and sidearm.
- After PLAN-weapon-models: `triggerGripPoint(box, type)` (pose/human_arm_pose.hpp); after PLAN-suit-pack-and-arms: `BodyLandmarks::backpack_rear`, 200/200/400 arm.
- ISSUES: "Weapon-carrier-arms leftovers" (d) (switch blend passes through the torso; the developer's animation follow-up, run log O3). This plan is that follow-up. Also "Utility-arm-rig leftovers" (a) (the two-segment arm cannot reach the held grip at downward aims), (e) (the outgoing side arm crosses the incoming pair gun at the hand-over point).

## Design

Notation: `h = detail::headingBasis(aim.frame)`, `R = h.right`, `F = h.horizontal`, `U = (0, 0, 1)`, `P(o) = detail::bodyPoint(state, h, o)`, `L = bodyLandmarks(p)`, `(x, y, z) = weaponFrameVec(weaponFoldedHalfExtents(weapon))` (right, up, forward half extents), `t = slotSwitchProgress(state, now)`. A box is written `{forward, up, right; center}`; `up == cross(right, forward)` holds in every keyframe below (right-handed).

### Stows (new `idleWeaponPose` for small and medium carriers)

`k_stow_gap = 5 mm` (engineering: "weapons bottom lies on the backpack"; a 5 mm gap keeps the faces from z-fighting).
- **Small** (draft "lowest ... front points left"): `{-R, -F, U; P(0, L.backpack_rear - k_stow_gap - y, L.backpack_bottom + x)}`. Bottom face on the plane `k_stow_gap` behind the pack, the gun's lower side (its `right` extent is vertical) on the pack's bottom.
- **Medium** ("above the smaller one ... pointing right"): `{+R, -F, -U; P(0, L.backpack_rear - k_stow_gap - y, L.backpack_top - x)}`: top-aligned with the pack.
- Both on the mirror plane (`right == 0`). When the small and medium guns together are taller than the pack (`2 x_small + 2 x_medium > 2 backpack_half.up`), they overlap by that excess; accepted and listed in the Doxygen. Planner's count: the medium suit with a disc S and a disc M overlaps by about 40 mm, and a ball launcher on the heavy's small carrier by about 80 mm.

`CarrierRests`, `derivedCarrierRests`, `k_carrier_rest_gap`, `k_carrier_rest_top_gap` are deleted; the stow rule reads `backpack_rear`, `backpack_bottom` and `backpack_top`.

### Swing keyframes (small slot; the medium slot is the exact mirror)

Anchors in the body frame: `handover` (existing, beside the right flank), `swing = (hip_half_width + hip_joint_radius + k_stow_gap, 0, L.hip_up)` (new `SuitGeometry::swing`, beside the right hip), and their `mirroredAcrossRight` for the left side.

| key | box `{forward, up, right; center}` |
|---|---|
| `S` stow | as above |
| `D` hip down (right) | `{-U, R, -F; P(swing) + R*y}`: pointing down beside the right hip, top face outward |
| `H` hand-over (right) | `{F, U, R; P(handover) + R*x}`: pointing ahead beside the right flank, inner face on the flank plane |
| `M` front left | `{-R, U, F; P(mirror(handover)) - R*z}`: turned to point left, rear face at the left flank |
| `B` hand-back (left) | `{-F, U, -R; P(mirror(handover)) - R*x}`: pointing back beside the left flank, inner face on the flank plane |
| `V` hip up (left) | `{U, -R, -F; P(mirror(swing)) - R*y}`: pointing up beside the left hip, top face outward |

Current slot (equip), with `G` = `heldWeaponPose`: `blend(S, D, 4t)` for `t < 1/4`; `blend(D, H, 4t - 1)` for `t < 1/2`; `blend(H, G, 2t - 1)` after. Previous slot (unequip, `t < 1`), with `G'` = `firingWeaponPose(slot)`: `blend(G', M, 4t)`; `blend(M, B, 4t - 1)`; `blend(B, V, 4t - 2)`; `blend(V, S, 4t - 3)`, one quarter each. `blend = blendWeaponPose`. At `t == 1/2` the equip box is exactly `H` and the unequip box exactly `B`.

Medium: every key mirrored across the mirror plane (`R → -R` in every axis and centre, anchors `mirroredAcrossRight`, then `right` negated so the box stays right-handed). The medium therefore stows pointing right, swings down around the left hip into the hands beside the left flank, and goes back pointing forward-right, back around the right hip pointing up (developer 2026-09-29, "mirror of small"). `handoverWeaponPose` is replaced by `swingKeyframe` (API below).

### Which member holds what

Ends: `front = B.center + B.forward * z`, `aft = B.center - B.forward * z`. For the small pair (mirror left and right members for the medium pair):
- At rest (the slot neither current nor the just-left previous slot): left member on `front`, right member on `aft` (the stowed gun points left).
- Equip (`s` current): right member on `aft` while `t <= 1/2`; left member folded for `t > 0`; both folded after `1/2`.
- Unequip (`s` the just-left previous slot, `t < 1`): both folded while `t < 1/2`; left member on `front` from `t >= 1/2`; right member folded until the switch ends (at `t = 1` the rest rule takes over).
- The reach solve, the candidate search and its clearance scoring (`reachWithCandidates`) are unchanged; only the targets and the hold windows change. "Other rest boxes" are the other pair's stow boxes.

Human arms: while the pair holds the gun (the equip before `1/2`, the unequip after `1/2`) the gun's own slot contributes no hand hold. The right hand holds `triggerGripPoint` of the blended box in the other half, and the left steady follows today's rule.

### Hanging idle (utility arm and heavy arm)

`ArmGeometry::idle_hang_back` is replaced by `idle_tilt_back` φ (degrees, multiple of 5 in [0, 45], draft "45 deg should be enough"). Keyframes (`side` mirrors `right` as today):
- `k_idle`: `(0, -sin φ, cos φ)`, `(0, -1, 0)`, `(0, 0, -1)`: segment 1 up, tilted back by φ; segment 2 straight back; segment 3 straight down.
- `k_weapon_idle`: the same first two; `segment[2] = (0, 0, -1)` for side +1 (the arm railgun hangs down) and `(0, 0, 1)` for side -1 (the large weapon's axis points up, muzzle up).
- Every keyframe that started from the idle (throw, placing, flag) keeps its definition; the blends start from the new idle.

`hangingWeaponPose(state, aim, side, half)` with effector `E` of `k_weapon_idle`:
- side +1 (arm railgun): `{-U, -F, R; E - U*z + (-F)*(-y)}`, i.e. hanging straight down, gripped at its rear end: `armGripPoint(result, -z) == E` (today's rule with θ = 0).
- side -1 (large weapon, draft "held at its front"): `{U, -F, R; E - U*z - F*y}`: muzzle up, the rail (bottom face) toward the pack, gripped at the rail's front: `armGripPoint(result, +z) == E`. The gun body hangs behind the effector, below it.

φ rule (replaces the `idle_hang_back` rule in `ArmGeometry`'s Doxygen): the smallest multiple of 5° in [0, 45] such that at level aim and yaw 0 on the suit, for every loadout-reachable stow (each small and medium carrier with each weapon `carrierClass` can put there, folded envelope) grown by 10 mm: (a) no point of the idle utility arm's three segment axes, grown by `segment_radius + 10`, enters a stow box; (b) the hanging railgun (side +1) and, on a suit with a large carrier, every large weapon hanging on side -1, grown by 10 mm, enter no stow box and have no point strictly inside a `suitBody` part; (c) segments 1 and 2 of the idle arm keep `head_radius + segment_radius + 20 mm` from the head centre. Computed with a throwaway probe; values recorded in `k_suit_geometries`' Sources. No solution in [0, 45] for a suit: stop and report the suit and clause.

### Heavy rail and large mount

Large arm grip (side -1), replacing `g` interpolation: target `T = lerp(armGripPoint(Bx, +z), triggerGripPoint(Bx, w), τ)` where `Bx` is the slot's drawn box (`weaponBoxPoses`) and `τ = t` while current, `1 - t` while the just-left previous slot, `0` at rest (hanging, front of rail). The arm is `solveTwoBone(root, T, l1, l2, hint)` as in `weaponArmPose` (new overload taking a point). The arm blends from its idle shape to the fire shape because the target moves; the gun slides along its own rail past the effector (the draft's "gun moves forward on the mount").

Large firing mount, all three suits (a large weapon is held only by the heavy; the value stays meaningful for the table): with `E_f` = the effector of `armForward(large root, level yaw-0 aim, armKeyframeDirections(k_weapon_fire, suit, -1), lengths, 2)` in the body frame and the class target of the large class `(x_L, y_L, z_L) = weaponClassTarget(k_large)`: `firing[k_left_shoulder] = E_f + F * (z_L + z_L * 2/3) + U * (y_L + k_weapon_trigger_half_extents.up) - (0, 0, eye_height)`, rounded to 5 mm per component. That is the muzzle anchor (inset 0) of a class-target large box whose trigger centre sits on `E_f` at level aim. Planner estimate for the heavy: about (-175, 140, 215) mm from the eye (today (-350, 500, 120)). The value stays a literal input per suit, computed from this construction with a throwaway probe (see the API sketch). `firing[k_right_shoulder]` keeps its literal (the arm railgun). The static_asserts change: the mirror assert between the two shoulders is removed; `k_left_shoulder` leaves the "grows with suit" assert. **The sim's firing point of every large weapon moves**; re-pin `k_kernel_identity_hash` in that commit, naming it.

Reach criterion: at level aim, for every large weapon on the heavy, `|triggerGripPoint(held box) - large root| <= l1 + l2`, so the effector lands on the trigger within 1e-6 mm. At other pitches the documented stretch fallback applies (unchanged).

### Minimal pair lengths

The pair segment length rule becomes: the smallest multiple of 10 mm, greater than `backpack_half.forward + 2 * segment_radius` (the first segment ends behind the pack), such that for every weapon `carrierClass` can put on that pair, every target the pair holds (the rest `front`/`aft`; the equip `aft` at `D` and at `H`; the unequip `front` at `B` and at `V`; mirrored for medium) lies within 9/10 of four segments from the member's waypoint `joint[1]` at level aim; the medium pair's length at least the small pair's. The 120 mm floor and "medium strictly longer" are dropped (draft "the minimum length necessary"). Computed by probe, recorded in Sources.

### Public API sketch

`unbound/modelling/suit/suit_geometry.hpp`:

```cpp
/// \brief ... `idle_tilt_back`: how far segment 1 of the idle utility arm (and of the heavy's
///   large arm) leans back from vertical; segment 2 then points straight back and segment 3 (or
///   the hanging weapon) straight down. A multiple of 5 degrees in [0, 45], the smallest for
///   which the rule of this plan holds (stows, hanging weapons, body, head).
struct ArmGeometry { FrameOffsetMm root; std::array<MilliMeterI32, 3> segment_lengths;
                     MilliMeterI32 segment_radius; DegreeI32 idle_tilt_back; };

/// \brief The gap between a stowed gun's bottom face and the pack's rear face.
inline constexpr MilliMeterI32 k_stow_gap = 5 * mm;

/// \brief The swing anchor beside the right hip: `(hip_half_width + hip_joint_radius +
///   k_stow_gap, 0, bodyLandmarks(p).hip_up)`. Pure integer arithmetic.
[[nodiscard]] constexpr FrameOffsetMm derivedSwing(BodyProportions const& p);

```

`SuitGeometry` gains `FrameOffsetMm swing` (`derivedSwing`); loses `rests`. `firing[k_left_shoulder]` stays a literal input per suit, now computed by the Design's "Large firing mount" construction with a throwaway probe (the `k_weapon_fire` directions need `tan`/`sqrt`, which are not constexpr in C++20), and recorded in `k_suit_geometries`' Sources with the rule and the date. A pose test asserts the relation: the class-target large box at that mount, level aim, yaw 0, has its trigger centre on `E_f` within 5 mm on every suit. The static_assert list changes as described in Design.

`src/unbound/pose/handover_pose.hpp`:

```cpp
/// \brief The named boxes of a pair-carried gun's switch path (plan Design table): `k_stow`,
///   `k_hip_down`, `k_hand_over`, `k_front_turned`, `k_hand_back`, `k_hip_up`.
enum class SwingKey : std::uint8_t { k_stow, k_hip_down, k_hand_over, k_front_turned,
                                     k_hand_back, k_hip_up };

/// \brief The box of `slot`'s gun at `key`, for its carrier (`carrierClass` `k_small` or
///   `k_medium`), per the plan's table: small as written, medium mirrored across the mirror plane
///   (anchors `mirroredAcrossRight`, `right` components negated, `right` axis negated). Half
///   extents `weaponFrameVec(weaponFoldedHalfExtents(weapon))`. Axes unit, orthogonal, `up ==
///   cross(right, forward)`. Depends on `aim.frame` through its heading only. Pure.
/// \pre `aim.frame` unit; `slot` is `k_weapon_1..4`, occupied, carried by `k_small` or `k_medium`.
[[nodiscard]] WeaponBoxPose swingKeyframe(PlayerState const& state, WeaponAim const& aim,
                                          InventorySlot slot, SwingKey key);
```

`src/unbound/pose/weapon_motion.hpp`: `idleWeaponPose` Doxygen's small/medium paragraph becomes "`swingKeyframe(..., k_stow)`" plus the overlap note. The large paragraph becomes "`hangingWeaponPose(state, aim.frame, -1, half)` (muzzle up, gripped at the rail's front)". `weaponBoxPoses` Doxygen replaces the hand-over paragraph with the quarter schedule above (equip: S→D→H→held; unequip: firing→M→B→V→S; `t` exactly at the boundaries gives the key).

`src/unbound/pose/arm_rig.hpp`: `armKeyframeDirections` Doxygen per the Design (φ, straight hang, side -1 weapon axis up); `hangingWeaponPose` per side as in Design; new:

```cpp
/// \brief The two-segment arm on `side` with its effector on `target`: `solveTwoBone(root,
///   target, l1, l2, hint)` with the `k_weapon_fire` hint of `weaponArmPose`; straight toward
///   `target` when it is out of reach. `weaponArmPose(state, aim, side, box, g)` equals this with
///   `target = armGripPoint(box, g)`. Pure.
/// \pre as `weaponArmRoot`.
[[nodiscard]] ChainPosture weaponArmPoseAt(PlayerState const& state, Vec3<double> const& aim_frame,
                                           double side, Vec3<Length> const& target);
```

`src/unbound/pose/carrier_arm_pose.hpp`: the target and hold-window paragraphs replaced by "Which member holds what" (the Design section, as prose with the formulas); the large arm paragraph replaced by the rail rule (`T` lerp by `τ`, `weaponArmPoseAt`). The clearance paragraph keeps its sentences, with "rest" meaning the stow boxes. It also adds: "At the six swing keys, each holding member's effector is on its target within `k_arm_chain_target_tolerance_mm` for every weapon of its reach set, on every suit, at level aim."

## Acceptance criteria

1. For every suit with a small (medium) carrier and every weapon `carrierClass` can put there, the rest box is the `k_stow` key: pointing left (right), bottom face `k_stow_gap` behind `backpack_rear`, bottom-aligned (top-aligned) with the pack, on the mirror plane.
2. The six keys of both classes are right-handed orthonormal boxes; the medium's are the small's mirrored; each pair of successive keys in both schedules is continuous (`weaponBoxPoses` at a boundary `t` equals the key).
3. The equip box is `D` (pointing straight down) at `t = 1/4`, `H` at `t = 1/2` and the held pose at `t = 1`; the unequip box is `B` at `1/2`, `V` (pointing straight up) at `3/4` and `S` at `1`.
4. Members hold per the schedule; each holding member's effector is on its target within `k_arm_chain_target_tolerance_mm` at rest and at the keys `D`, `H` (equip) and `B`, `V` (unequip), for every weapon of the pair's reach set on every suit at level aim.
5. `idle_tilt_back` per suit is the minimal value of its rule, in [0, 45]; `idle_hang_back` no longer exists.
6. On the heavy, the large weapon at rest hangs muzzle up with `armGripPoint(box, +z)` on the large arm's effector (1e-9 mm); fully equipped at level aim the large arm's effector is on `triggerGripPoint` within 1e-6 mm for every large weapon.
7. `firing[k_left_shoulder]` satisfies the "Large firing mount" construction on every suit (trigger relation within 5 mm); the right shoulder is unchanged; the kernel hash re-pinned once, in that commit, with the reason.
8. The pair segment lengths are the minimum of the new rule (recorded); the first segment still ends behind the pack.
9. The existing clearance contracts that remain (torso, width bound at rest, forearm rests, firing pose clearance) pass without relaxed bounds.
10. `bazel test //...` green; dependency check passes (no new edge).

## Test contract

`swingKeyframe`: per key and class, the axes relations of the table (`forward`, `up`, `right` in terms of `R`, `F`, `U`), orthonormal and right-handed; the centre relations (stow: bottom face plane at `backpack_rear - k_stow_gap`, bottom/top alignment; `D`/`V`: inner face on the swing anchor's plane; `H`/`B`: inner face on the hand-over plane); the medium key equals the small key's mirror image (compare with a hand-mirrored box); heading covariance (yaw rotates everything about the feet); pitch invariance.

`weaponBoxPoses`: for a pair-carried current slot, at `t` in {0, 1/8, 1/4, 3/8, 1/2, 3/4, 1}, the box equals the documented blend (and the key at quarter boundaries); for the previous slot likewise; at `t = 1/8` the equip box's `forward` has a negative world-`z` component (it is turning down), and at `t = 5/8` the unequip box's `forward` has a positive one.

`carrierArmPoses`: the hold windows (which member reaches, which is folded) at `t` just below and above each boundary; criterion 4's sweep (suits × reach-set weapons × keys, level aim); the large arm criterion 6 and the rest grip; folded members unchanged.

`armKeyframeDirections` / `hangingWeaponPose`: unit directions; `k_idle` segment 3 straight down; segment 1 tilted back by `idle_tilt_back`; side -1 weapon axis straight up; `armGripPoint` identities of criterion 6 and the side +1 rear-end grip.

`weaponArmPoseAt`: equals `weaponArmPose` for `target = armGripPoint(box, g)`; effector on a reachable target within 1e-6 mm; straight toward an unreachable one; segments exact.

`derivedSwing`: the formula. `firing[k_left_shoulder]`: the construction checked in pose (the class-target box at that mount, level aim, has its trigger on `E_f` within 5 mm).

Rule tests (modelling or pose, per suit): the φ rule's clauses hold at `idle_tilt_back` and at least one fails at `idle_tilt_back - 5°` (minimality) unless it is 0; the pair-length rule likewise at `length` and `length - 10 mm`.

Smoke (scene viewer, for the art critic, 1920x1080, each suit's default loadout): back and side view at rest; a switch into and out of each pair-carried slot, shot at `t` = 0, 1/8, 1/4, 3/8, 1/2, 5/8, 3/4, 7/8, 1 of the switch (the viewer steps ticks; 150 ms = 15 ticks, so ticks 0, 2, 4, 6, 8, 10, 11, 13, 15); the heavy's large weapon hanging, half-drawn and firing, side view.

Do not test: the recorded φ, pair lengths and the heavy's new mount in mm, the overlap sizes, the colour of anything.

## Playtest steps

`./play`, local, 3D, third person (Z to port 1, orbit with the side view if needed). **Use PLAN-dev-time-scale's slow motion: Keypad - down to 10 % (18 presses)**; a switch then takes 1.5 s.

1. **Stows.** Medium suit, default loadout, stand still, look from behind. Correct: the small gun lies across the lower back pointing left, the medium gun across the upper back pointing right, both flat on the pack; the utility arm hangs straight down behind them, its first segment leaning back. Wrong: guns standing upright; the arm's hanging segment inside a gun.
2. **Small equip.** At 10 %, select the small slot. Correct: the left carrier lets go, the right carrier swings the gun down past the right hip (pointing at the ground for a moment), then forward beside the right flank, where the right hand closes on the trigger and brings it up. Wrong: the gun passes through the torso or legs; the hand grabs air.
3. **Small unequip.** Switch to another slot. Correct: the gun turns its front to the left, the left carrier takes its front beside the left flank, swings it up past the left hip (pointing up) and lays it back across the lower pack. Over-corrected: arms flailing wide of the body.
4. **Medium.** Repeat 2 and 3 with the medium slot. Correct: everything mirrored (down past the left hip on equip, up past the right hip on unequip).
5. **Heavy weapon.** Heavy, default loadout, select the large slot at 10 %. Correct: the gun hangs muzzle up behind the pack, held at its top end; while drawing, the arm lifts a little and the gun slides forward along its underside until the hand sits at the trigger, the gun over the left shoulder. Wrong: the hand leaves the gun, or the gun passes through the head.
6. **Aim.** Heavy with the large weapon at normal speed (Keypad *): fire at a wall at 10 m, level and 30° down. Correct: rounds leave from the muzzle and land at the crosshair.
7. **Light.** Light suit: its one small gun stows low and centred; the arm railgun (weapon arm loadout) hangs straight down.

## Sequencing

Each step builds and passes `bazel test //...` on its own.

1. Stows: `k_stow_gap`, `swingKeyframe(k_stow)`, `idleWeaponPose` small/medium via it; delete `CarrierRests`; carrier targets at rest (front/aft by pointing direction); re-derive `idle_hang_back` (still the old rule) and the pair lengths (old rule) for the new stows. Everything else as before (the old hand-over path still runs).
2. Hanging idle: `idle_tilt_back` and its rule replace `idle_hang_back`; keyframes; `hangingWeaponPose` per side (the large weapon muzzle up, gripped at its front); tests.
3. Swing path: `derivedSwing`, the other five keys, `weaponBoxPoses` schedule, member hold windows, human hand windows; delete `handoverWeaponPose`; new minimal pair-length rule re-derived; tests.
4. Heavy rail and mount: `weaponArmPoseAt`, the rail target, the re-computed `firing[k_left_shoulder]` input rows, the static_assert changes, kernel hash re-pin; tests.

Not parallel with PLAN-weapon-models, PLAN-wrist-laser (both touch `human_arm_pose.hpp`) or PLAN-reload-and-flag-reach (`weapon_motion.hpp`).

## Out of scope / follow-ups

- Stows that never overlap on oversize combinations (disc S + disc M on the medium, ball launcher on the heavy's small carrier).
- A rail grip for the arm railgun.
- Frame-to-frame continuity of the reach candidate during a swing (ISSUES "Utility-arm-rig leftovers" (i)): not guaranteed here either.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge.
- [x] Simulation invariants hold; the large mount moves through modelling data (hash re-pin named).
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
