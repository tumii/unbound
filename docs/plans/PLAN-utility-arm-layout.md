# PLAN-utility-arm-layout: arm bases, arm length, hang and firing poses searched until every arm gun has a clip-free firing solution at every pitch; the hand-held keyframes

Status: ready
High pair: yes (modelling, physics, animation and a new tool change together; a sim value change with a kernel-hash update; a search whose output is pasted into the suit table; a switch-rule rewrite in three animation headers)
Backlog source: docs/backlog/remodelling-prompt.md, "Step 3: model the utility arm and weapons" (step 3 of 5 of the player-model redesign). This is plan 3a. Plan 3b, docs/plans/PLAN-arm-weapon-ready.md (to be written next), animates the ready/stow between the poses this plan fixes.
Concept sources:
- `csvs/unbound - armors - public summary.csv` rows ",general,""... along the 'spine' of the armors there is an array of small robotic arms. in addition to those, there is one major (main-) arm at the top of the array (between upper shoulders).""" and ",main arm,""has approximately the same size as a normal arm. hand actuator interchangable (arm-slot) ... when used as weapon slot, is aimed with targeting laser""" (the arm-length preference L5).
- `csvs/unbound - weapons - public summary.csv` row ",railgun,""as many shots as grenade slots, shots special reeeealy fast projectile""" (the railgun stays an arm-slot weapon; its length is a developer decision, D5).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

The draft, quoted (Step 3 only):
- "Given the fixed other positions, the utility arm base is at the top center of the backpack directly behind the player neck for medium and light. For heavy, there are two utility arm bases, to the left and to the right; in y middle between the pods and the head."
- "Stowed weapons are placed as they are now, lying flat on the backpack (their down pointing backwards, their muzzle pointing left."
- "The utility arms rest position and arm-segment lengths is chosen such that * no clipping with any weapon on any suit * aiming of arm weapons has fireing solutions for all angles"
- "Note that weapons mounted on the arm may move freely (rail attached) and are assumed to be mounted instead of the third segment, i.e., straight downward aim should be possible with the arm segments reaching around the head (trivial for heavy, but that one has a larger chest) and pointing forward (the gun then downward)."
- "Else for the weapons we just set the key frames (stow positon, hand over positon (muzzle down, grip back, right of right hip, slighly before body so real arm can comfortably grip) and fireing position."
- The stow/ready animation requirements (hanging gun clips no other stowed weapon, zero margin; no clipping and no snappy motion while readying; the rail glide; light/medium central stow and right-shoulder aim; heavy stows left and right of centre, fires left and right of the head) are plan 3b's. This plan fixes the hang and the firing poses they run between.
- "side-arm utility-arm handling can be postponed, these shall use the third segment and have the grip in the end-effector of the arm."
- Whole-procedure hint: "Any constraints on parts that will be reworked can be ignored in the former steps." The small and medium carrier pairs are re-added in step 5 ("Here is the step were actually the auxilliary arms are re-added"), so their reach is measured here, not promised.

## Developer decisions (planning session 2026-10-05)

- D1 Two plans. 3a (this) covers the static poses: bases, segment length, the hang, the hand-over and firing keys, and a firing solution at every aim. A deterministic search tool finds the numbers (as PLAN-thruster-layout did) and tests then assert them. 3b covers the motion between them.
- D2 The heavy's left arm is the mirror twin of the utility arm, with the same base rule and the same segment lengths. It carries the large-carrier gun (a `k_large` weapon, or a medium gun on the large carrier) and fires left of the head. The right arm keeps the arm slot, throws, grapple and items, and fires right of the head. Developer: "the weapon carrying utility arm shall always be 2 segment (if we find solutions for it, if not, we might have to adapt)". The gun takes the place of the third segment.
- D3 The search may move the arm-gun firing points (`firing[k_right_shoulder]`, and on the heavy `firing[k_left_shoulder]`). It may also move `firing[k_hand]` and `firing[k_sidearm]` where that is needed to restore gun-vs-body clearance (the ~30 mm heavy chaingun and impaler clip of PLAN-mannequin-skeleton). The human arm's reach to the moved grip stays measured until step 5. These are sim values; the kernel identity hash changes in its own commit.
- D4 One hand-over key at the right hip for small- and medium-carrier guns. It replaces today's `k_hand_over` and `k_hip_down`. The left-side return keys stay until step 5. Carrier-pair and human-arm reach to the new key is measured, not promised.
- D5 "search and decide" where the stowed arm gun hangs, muzzle up. "the railgun must be reduced in size anyway ... do it here, shall be 80cm long".
- D6 Flames may pass through the arms and the hanging guns. They are not thruster obstacles (as the human arms in PLAN-thruster-orbs P5). This revises the earlier "only at rest" answer: the light's centre column behind the stows is crossed by both shoulder orbs' back-inward diagonals at three heights about 220 mm apart, and the mains block it below about 1140 mm, so no 80 cm gun fits.
- D7 Heavy bases: centre-to-centre midpoint between the shoulder orb and the head as the initial guess. Developer: "the packs dimensions are not really fixed, so if they need to be increased some mm that is fine, the pack is a degree of freedom, the orbs should be fixed by now. the arm is the tuning parameter, put it where we find a good solution for stow and fire." So the heavy base's `right` is searched, and the pack's top half width may grow to carry it.
- D8 Medium-carrier guns follow the small-carrier switch rules everywhere. The right hand takes the gun at the right-hip key. The outgoing gun goes back along the small's left-flank path. The medium's mirrored keys and the left-hand catch go away.

## Planner decisions for this plan

- L1 Every searched value (arm segment length `l`, fire hint, hang, heavy root `right` and pack top width, `idle_tilt_back`, the four firing offsets) is the output of the deterministic tool `tools/arm_layout`, pasted into `k_suit_geometry_inputs`. Nothing is hand-tuned. A hand edit is allowed only if it is logged in the run log with its reason.
- L2 One promise model, used by the tool and by the tests alike: `animation:arm_layout` (Design §Layout model). It evaluates a candidate layout in the body frame without reading the arm, firing or pack fields of the suit table. A consistency test proves that for the table's own layout it equals the runtime poses (`armPose`, `carrierArmPoses`, `armWeaponBoxPose`, `idleWeaponPose`).
- L3 Both weapon-arm segments have one length `l` (multiple of 10 mm). Reasons: the large arm's `CarrierArmGeometry` has one `segment_length`, and an equal-segment two-bone arm folds fully, so short reaches never fail. The third (hand) segment of the utility arm stays 400 mm (`k_utility_arm_hand_segment_length`). The throw, flag and placing keyframes are not in the draft.
- L4 Clearance layers:
  - The robot arms and the arm guns must clear the drawn (inflated) body. They are attachments placed freely, and the drawn mannequin is what the player sees.
  - The hand-held guns must clear the core (un-inflated) body. They sit in the inflated hands, and PLAN-mannequin-skeleton accepts inflation clipping.
  - The pack, the orbs and the stows are exact solids in both cases.
- L5 The arm-length preference is the concept row "approximately the same size as a normal arm": `2 l` near the suit's `upper_arm_length + forearm_length`.
- L6 The promises quantify over the pitch set `k_arm_layout_pitches`: -89, -85, -80, …, +80, +85, +89 degrees (37 values; 89 is the aim frame's elevation cap `k_aim_frame_max_elevation`). Yaw is fixed (the model frame); the target is 10 m out on the view ray; zero body motion. The drawn arm's continuity is asserted separately at every whole degree (A6).
- L7 The drawn slide is the midpoint of the arm's comfortable reach interval on the rail (Design §Drawn pose). It replaces `railDrawnSlide` and the `k_weapon_fire` keyframe it read: a midpoint is continuous in the aim wherever the interval is non-empty and keeps the arm off full stretch.
- L8 Side arms in the arm slot (`k_side_arm` weapons with `ArmItem::k_weapon`) are postponed (draft). They hang and draw by the same rules, but no promise covers them, and their failures are not violations.

## Goal

The utility arm gets its final mid-detail layout. On the light and medium it is one arm on the pack's top centre behind the neck. On the heavy it is two mirrored arms between the shoulder orbs and the head. Every arm gun hangs muzzle up behind the stows without touching them, the body, the pack, the orbs or the other hanging gun. Every arm gun has a clip-free firing pose at every aim from straight down to straight up. Hand-held guns get their final keys: the stow as today, one hand-over key at the right hip, and firing positions that clear the core body at every pitch. Plan 3b, then step 4's high-detail refit and step 5's handover animation build on these fixed poses.

## Scope

- In:
  - The railgun's envelope becomes 80 cm long (D5).
  - The arm data: per-suit `l`, the fire hint, the hang, the heavy root `right` (searched), the large arm as the mirror twin (D2), the derived release and throw offsets, and the heavy pack top width (D7).
  - Keyframes and poses:
    - every arm gun hangs muzzle up from the claws (`k_weapon_idle`, `hangingWeaponPose`);
    - the drawn slide is the reach midpoint (L7);
    - `railArmPose` bends toward the suit's fire hint;
    - at the settled ends the arm is exactly the hang FK or the drawn solve.
  - The layout model `animation:arm_layout` with its violation predicates and the consistency test.
  - The search library and binary `tools/arm_layout`.
  - The searched rows, the kernel-hash commit, and the assertions A3 to A7.
  - The hand-held keys: the new `k_hand_over` at the right hip (`k_hip_down` removed), medium = small switch rules (D8), and the searched `firing[k_hand]`/`firing[k_sidearm]` with the restored core-layer clearance (A9).
  - Three scene scripts at 720p for the art critic.
- Out (do not add):
  - The ready/stow motion of arm guns (the glide, no-clip and no-snap mid-draw): plan 3b. Until then the mid-draw path is today's blend and chase, measured.
  - Thruster obstacles for arms or guns (D6).
  - Carrier-pair geometry and its reach (step 5).
  - Human-arm reach to the hand-over key or the moved hand mounts (step 5).
  - Side-arm handling by the utility arm (L8).
  - The throw, flag and placing keyframes beyond re-deriving a documented constant whose own rule fails (Design §Utility keyframes).
  - High-detail meshes (step 4).
  - Changing stows, orbs, cones, fire rules or any pack field other than the heavy's `backpack_top_half_right`.

## Current state (after PLAN-mannequin-skeleton, PLAN-joint-limits, PLAN-thruster-orbs, PLAN-thruster-layout)

Read the merged code; names below are as on the PLAN-mannequin-skeleton branch plus the PLAN-thruster-orbs renames (`backpack_half.right` → `backpack_top_half_right`, `backpack_half.forward` → `backpack_half_forward`).

- `unbound/modelling/suit/suit_geometry.hpp`:
  - `ArmGeometry {root, segment_lengths, segment_radius, idle_tilt_back}`, `k_utility_arm_segment_lengths` {200, 200, 400}, `k_utility_arm_segment_radius` 35, `k_arm_release_offset` (229, 457, 323);
  - `derivedArmRoot(p, capacity)` (`(large ? top_half_right * 4 / 5 : 0, L.backpack_rear, L.backpack_top)`), `derivedThrowOffset(root, eye)`, `derivedCarrierArms` (large arm at `(-(top_half_right*4/5), L.backpack_forward + half_forward, L.backpack_top)`), `derivedHandover`, `derivedSwing`;
  - the firing table: hand, left shoulder, right shoulder, throw (derived), sidearm; `SuitGeometryInputs`;
  - the long `idle_tilt_back` rule on `ArmGeometry`; `firingGrowsWithSuit`.
- `src/unbound/physics/weapon_pose.hpp`: `firingPoint` (shoulder mounts turn rigidly about the shoulder line; hand and sidearm add `firingSteepStandoff`), `firingWeaponPose`, `grappleMuzzlePoint` (= `k_right_shoulder`), `throwOrigin` (= `k_throw`). These are what the simulation's launch bases read (`physics/action_gate.hpp`).
- `src/unbound/animation/arm_rig.hpp`: `ArmKeyframe` (incl. `k_weapon_idle`, `k_weapon_fire`), `k_arm_weapon_fire_elevation_deg`, `armKeyframeDirections`, `armForward`, `weaponArmRoot` (side -1 reads `carriers.large_arm.root`), `armGripPoint`, `hangingWeaponPose` (side +1 hangs muzzle down, side -1 muzzle up).
- `src/unbound/animation/rail_arm.hpp`: `k_rail_arm_outward_deg` (30), `k_rail_arm_soft_reach_band` (0.05), `railSlideLimit`, `railClawAnchor`, `railRestSlide`, `railDrawnSlide`, `RailArmPose`, `railArmPose`.
- `src/unbound/animation/arm_pose.hpp`: `armWeaponBoxPose` (blend hang → held with `detail::rollingWeaponBlend`; grapple via `grappleLauncherVias`), `armPose` (k_weapon/k_grapple: `railArmPose` with a slide lerped from rest to drawn; other items: the 3-segment keyframes). Its long promise/measurement list (STATUS "Every robot-carried gun rides a rail", ISSUES "Weapon-arm-rails leftovers" (a)–(g)).
- `src/unbound/animation/carrier_arm_pose.hpp/.cpp`: the pairs and the large arm (`railArmPose` on side -1).
- `src/unbound/animation/handover_pose.hpp`: `SwingKey {k_stow, k_hip_down, k_hand_over, k_front_turned, k_hand_back, k_hip_up}`, `detail::swingKeyframeFor` (medium keys mirrored), `currentSlotNeedsHand`, `returnsBesideOwnFlank`, `unequipSwingPose`.
- `src/unbound/animation/weapon_motion.hpp`: `idleWeaponPose` (k_large hangs via `hangingWeaponPose(-1)`), `weaponBoxPoses` (equip S→D→H→G), `largeDrawBow`, `weaponOpenFraction`.
- `src/unbound/animation/human_arm_pose.hpp`: `humanArmPoses`' switch rules (small: right hand at H; medium: left hand catches at the mirrored H and hands to the right).
- `unbound/modelling/weapon/weapon_geometry.hpp`: `weaponBoxHalfExtents(k_railgun)` (60, 550, 60); `weaponRail`, `weaponFoldedHalfExtents`, `weaponGripHalfExtents`, `weaponTriggerBox`, `k_grapple_launcher_half_extents`.
- `src/unbound/animation/thruster_firing.hpp`: `suitThrusterFieldViolations(suit, length)`, asserted empty by PLAN-thruster-layout (its B2).
- `unbound/game/loadout.hpp`: `fitsArmSlot` (arm items, railgun, side-arm and small weapons), `carrierClass`.
- STATUS "Every robot-carried gun rides a rail" and "Large weapons ride a rail"; ISSUES "Weapon-arm-rails leftovers" (a)–(l), "Large-weapon-rail leftovers"; the "Demoted" tables of PLAN-mannequin-skeleton and PLAN-thruster-orbs (moved to ISSUES at their merges): the family (b) and (c) entries are this plan's to restore or re-measure.
- Tools may depend on `//unbound/...` and `//src/unbound/...` libraries (as `tools/scene_viewer` and `tools/thruster_layout` do).

## Design

### 1. Railgun (modelling)

- `weaponBoxHalfExtents(k_railgun)` = (60, 400, 60). Its Doxygen says "80 cm long, developer 2026-10-05". `k_railgun_parts` follows automatically.
- No sim value changes: `muzzlePoint` and every launch basis read the firing point and the muzzle anchor relative to the front face, never the length. The arm-slot draw and hang change visibly. Tests that pin 550 or the 1.1 m length are rewritten to the relation, not the literal.

### 2. Arm data (modelling, `suit_geometry.hpp`)

```
struct ArmHang      { DegreeI32 segment1_back; DegreeI32 segment2_back; MilliMeterI32 rear_drop; };
struct ArmFireHint  { DegreeI32 polar; DegreeI32 azimuth; };
struct ArmGeometry  { FrameOffsetMm root; std::array<MilliMeterI32, 3> segment_lengths;
                      MilliMeterI32 segment_radius; DegreeI32 idle_tilt_back;
                      ArmHang hang; ArmFireHint fire_hint; };
```

- `k_utility_arm_segment_lengths` is removed.
- New `k_utility_arm_hand_segment_length = 400 * mm` (the former third segment, unchanged).
- `segment_lengths = {l, l, k_utility_arm_hand_segment_length}`.
- `SuitGeometryInputs` gains `arm_root_right` (MilliMeterI32), `weapon_arm_segment_length` (`l`), `arm_hang` and `arm_fire_hint`.
- `derivedArmRoot(p, root_right) = (root_right, L.backpack_rear, L.backpack_top)`. The draft's "top center of the backpack directly behind the neck" is the pack's top rear edge, as today.
  - Rows with `capacity.large == 0` have `arm_root_right == 0` (static_asserted).
  - On the heavy (`capacity.large > 0`) `arm_root_right > 0` and `arm_root_right + k_utility_arm_segment_radius <= backpack_top_half_right` (static_asserted; the base sits on the pack's top, D7).
- `derivedArmReleaseOffset(l)` = `(round(2l sin 35°), k_utility_arm_hand_segment_length + round(2l cos 35° sin 10°), round(2l cos 35° cos 10°))`.
  - This is today's `k_arm_release_offset` formula with `l12 = 2l`; at `l = 200` it gives (229, 457, 323).
  - Use `detail::constexprSin`/`constexprCos` and `roundedMm` from weapon_geometry.hpp.
  - `k_arm_release_offset` is removed.
- `derivedThrowOffset(root, release, eye_height) = root + release - (0, 0, eye_height)`.
- `derivedCarrierArms(p, capacity, lengths, arm_root, l)`: the large arm (when `capacity.large > 0`) has `root = mirroredAcrossRight(arm_root)`, `segment_length = l` and `segment_radius = k_utility_arm_segment_radius`. The pairs are unchanged.
- `makeSuitGeometry` writes `arm = {derivedArmRoot(p, in.arm_root_right), {l, l, 400}, 35, idle_tilt_back, arm_hang, arm_fire_hint}` and `firing[k_throw] = derivedThrowOffset(arm.root, derivedArmReleaseOffset(l), eye)`.
- New static_asserted relations per row:
  - `l` is a multiple of 10 in [150, 450];
  - `hang.segment1_back` and `hang.segment2_back` are in [0, 180], multiples of 5;
  - `hang.rear_drop` is a multiple of 10 in [-200, 1000];
  - `fire_hint.polar` is in [0, 180] and `fire_hint.azimuth` in [-180, 180], both multiples of 5;
  - on a suit with a large carrier, `firing[k_left_shoulder] == mirroredAcrossRight(firing[k_right_shoulder])` (D2: twin arms, twin mounts).
- Removed relations: the old root formula (`top_half_right * 4 / 5`) and the old large-arm root formula.
- Kept: `firingGrowsWithSuit` (hand, right shoulder, sidearm magnitudes non-decreasing light → medium → heavy). The search keeps it (Design §5).
- The `ArmGeometry` Doxygen is rewritten: what each field means (below), and the Sources (searched by `tools/arm_layout`, PLAN-utility-arm-layout).
  - The old `idle_tilt_back` clauses (b) (hanging guns vs stows) are superseded by the hang promise (A4).
  - Clauses (a) and (c) stay. A new clause (b') is added: on the heavy the idle three-segment utility arm, grown by `segment_radius + 10 mm`, enters no left hanging gun of `armGunSet(heavy, -1)`, each grown by 10 mm.
- Field meanings (body frame):
  - `hang` is the hanging weapon arm's segments 1 and 2 as angles from straight up toward straight back in the vertical plane through the root (`(0, -sin a, cos a)`), plus how far below the effector the hanging gun's rear (lower) face sits.
  - `fire_hint` is the drawn arm's elbow hint as polar angle from up and azimuth from forward toward the arm's own side (chest frame).

### 3. Hang and drawn poses (animation)

`arm_rig.hpp`:
- `armKeyframeDirections(k_weapon_idle, suit, side)`:
  - segment 1 = `(0, -sin a1, cos a1)` and segment 2 = `(0, -sin a2, cos a2)`, with `a1 = arm.hang.segment1_back` and `a2 = arm.hang.segment2_back`;
  - `segment[2] = (0, 0, 1)` on both sides (the gun's axis, muzzle up).
  - The side flip negates `x`, which is 0 here.
- `k_weapon_fire` and `k_arm_weapon_fire_elevation_deg` are removed (L7).
- `detail::weaponArmRootOn(state, torso, side)`: side -1 reads `carriers.large_arm.root`, which is now the mirror of `arm.root`.
- New `railHangSlide(rail, half_extents, rear_drop)` = `clamp(rear_drop - z - o.z, -L, L)`, with `z = half_extents.z`, `o = weaponFrameVec(rail.offset)` and `L = railSlideLimit(rail)`. This is the slide whose claw anchor puts the gun's rear face `rear_drop` below the anchor when it is not clamped. `railSlideLimit` and `railClawAnchor` move from `rail_arm.hpp` into `arm_rig.hpp` (`rail_arm.hpp` includes `arm_rig.hpp`), so the hang can be placed without a cycle.
- New `hangingWeaponBox(effector, chest, half_extents, rail, slide)` returns the gun hanging muzzle up from claws at `slide` whose anchor is `effector`:
  - `forward = chest.up`, `up = -chest.forward` (the rail and bottom face toward the pack), `right = cross(forward, up) = chest.right`;
  - the centre is chosen so that `railClawAnchor(result, rail, slide) == effector` within 1e-9 mm.
- `hangingWeaponPose(state, aim_frame, side, type, motion)` replaces the `half_extents` overload:
  - `half = weaponFrameVec(type == k_grapple ? k_grapple_launcher_half_extents : weaponFoldedHalfExtents(type))`;
  - `rail = *weaponRail(type, side > 0 ? k_arm : k_large)`;
  - `E` = the `k_weapon_idle` FK effector on the posed chest;
  - result: `hangingWeaponBox(E, Q, half, rail, railHangSlide(rail, half, hang.rear_drop))`.
  - Callers: `idleWeaponPose` (k_large), `armWeaponBoxPose`, the grapple path.

`rail_arm.hpp`:
- `k_rail_arm_outward_deg`, `railRestSlide` and `railDrawnSlide` are removed.
- New `RailReach {Length low; Length high;}` and `railReachInterval(root, comfort, box, rail)`. These are the closed-form interval of `railArmPose`'s current Doxygen (`I`), factored out, `nullopt` when empty.
- New `railReachSlide(root, comfort, box, rail)`:
  - interval non-empty: `(low + high) / 2`;
  - interval empty: the slide minimising `|anchor - root|` (as today's empty case).
- New pure `railArmSolve(root, l1, l2, hint, box, rail, preferred) -> RailArmPose`. It holds today's `railArmPose` body after the root and hint are known (reach interval, clamp, soft band, `solveTwoBone`), bit for bit.
- New `railArmFireHint(chest, fire_hint, side)` = `boneDirection(chest, (side * sin θ sin φ, sin θ cos φ, cos θ))`.
- `railArmPose(state, aim_frame, side, box, rail, preferred, motion)` = `railArmSolve(weaponArmRoot, l, l, railArmFireHint(Q, arm.fire_hint, side), box, rail, preferred)`.

`arm_pose.hpp` and `carrier_arm_pose`:
- `armPose` (k_weapon, k_grapple) and the large arm of `carrierArmPoses`:
  - at `tau == 0` the joints are exactly `armForward(root, Q, armKeyframeDirections(k_weapon_idle, suit, side), {l, l}, 2)`;
  - at `tau == 1`, `railArmPose` with `preferred = railReachSlide(root, comfort, held, rail)` (so the slide is the reach midpoint);
  - in between, today's lerp of the preferred slide, from `railHangSlide(...)` to the drawn slide, with today's gun path.
  - The mid-draw behaviour is measured, not promised: "measured, not promised (PLAN-utility-arm-layout; restored in PLAN-arm-weapon-ready)".
  - `armWeaponBoxPose` and `weaponBoxPoses` keep their blend structure on the new hanging box; `largeDrawBow` stays.

### 4. Layout model (`src/unbound/animation/arm_layout.hpp/.cpp`, target `:arm_layout`)

Model frame:
- The body frame read as world coordinates: `x` right, `y` forward, `z` up, feet at the origin.
- It is the frame of a `PlayerState` at the origin with `look.view_yaw` = 90 degrees, zero motion. The chest frame's axes are the unit axes.
- Pitch `p`: `view = (0, cos p, sin p)`, target `eye + view * 10 000 mm` (`eye = (0, 0, eye_up)`), so `aim.frame = view` for every `p` in the pitch set.

`ArmLayout` holds every candidate value. Nothing else of the suit table that the search moves is read:
- `BodyProportions body` (only `backpack_top_half_right` may differ from the row);
- `FrameOffsetMm root` (side +1; side -1 is its mirror);
- `MilliMeterI32 segment_length`;
- `ArmFireHint fire_hint`;
- `ArmHang hang`;
- `DegreeI32 idle_tilt_back`;
- `FrameOffsetMm right_shoulder` (the `firing[k_right_shoulder]` offset; side -1 uses its mirror).

The fixed inputs are read from the table: suit type, eye height, `shoulder_up`, thrusters, stows (`detail::swingKeyframeFor(..., k_stow)` on the model state; they read only the pack's rear, top and bottom and the small pair radius, which the search never moves).

Solids (all in the model frame):
- Body `B` = `buildBody(layout.body)` parts at rest, excluding the human arm kinds `k_upper_arm`, `k_elbow_joint`, `k_forearm` and `k_hand` (step 5 moves them). `k_shoulder_joint` is included.
- Orbs `O` = `suitThrusters(suit)` balls.
- Stows `S` = the `k_stow` box (folded half extents, with its trigger box as a second solid) of every weapon the suit's small carrier can stow (side arm, small) and its medium carrier can stow (side arm, small, medium), except `k_ball_launcher`, each taken alone.

Arm-gun set `armGunSet(suit, side)`:
- side +1: `k_railgun`, `k_grapple` and every `k_small` weapon except `k_ball_launcher` (arm-slot guns, L8 excludes side arms);
- side -1 (only a suit with a large carrier): every `k_large` weapon and every `k_medium` weapon (a medium gun on the large carrier);
- table order, deduplicated.

Sampling:
- Segment axes: 41 points per segment, ends included.
- Gun parts are `weaponPartPoses(box, w, 0, f, 0, c)` with `c = side > 0 ? k_arm : k_large`. `f` is the fold of a settled draw for the drawn pose and the rest fold for the hang (the values `weaponOpenFraction` gives at `t = 1` and at rest).
  - `k_box` parts: a 5 × 5 grid on each face, edges included.
  - `k_cylinder` parts: 16 around × 9 along on the mantle plus each cap's centre.
  - `k_frustum` parts: as the cylinder, on the cone mantle.
- "Inside" means `bodyPartOutsideMm < 0` for a body part, distance to the centre below the radius for an orb, and strictly inside for a box.

Drawn pose at pitch `p`, gun `w`, side `s`:
- `F = detail::mountPoint(...)` with the offset `layout.right_shoulder` (mirrored for `s = -1`). `detail::mountPoint` is the factored body of `firingPoint`, bit-identical; shoulder mounts have no standoff.
- `H = detail::weaponPoseAt(F, aim, w)`, the factored body of `firingWeaponPose`. For `k_grapple`, `detail::grappleBoxAt(F, aim)` (the factored `grappleLauncherHeldPose`).
- `rail = *weaponRail(w, c)`; `R` the root (mirrored for `s = -1`); `comfort = (1 - k_rail_arm_soft_reach_band) * 2 l`; `slide = railReachSlide(R, comfort, H, rail)`; `T = railClawAnchor(H, rail, slide)`; `h = railArmFireHint(identity chest, fire_hint, s)`; `arm = railArmSolve(R, l, l, h, H, rail, slide)`.

Firing violations (`ArmViolationKind`), one per `(side, gun, pitch, kind)`, the obstacle being the first hit in solid order:
- `k_unreached`: `railReachInterval` empty.
- `k_hint_chord`: the angle between `h` and `T - R` is below `k_arm_hint_chord_min_deg` (20 degrees, engineering: keeps the elbow from flipping).
- `k_arm_body`: a segment sample lies within `segment_radius` of a part of `B` other than `k_backpack` (the arm's mount, as in the existing promises).
- `k_arm_orb`: a segment sample lies within `segment_radius + r` of an orb centre.
- `k_arm_gun`: a segment sample lies within `segment_radius` of a gun part, ignoring samples within `2 * segment_radius` of the effector (the claws' region).
- `k_gun_body`: a gun sample lies inside a part of `B`, `k_backpack` included.
- `k_gun_orb`: a gun sample lies inside an orb.

Hang at side `s`:
- `E` = the `k_weapon_idle` FK effector of `layout.hang` from `R`;
- every gun `w` of `armGunSet(suit, s)` is placed as `hangingWeaponBox(E, I, half_w, rail_w, railHangSlide(rail_w, half_w, rear_drop))`.

Hang violations, one per `(side, gun, kind, obstacle)`:
- `k_arm_body`: as for firing, and additionally within `segment_radius + 20 mm` of `k_head` or `k_jaw` (today's head rule (c)).
- `k_arm_orb`: as for firing.
- `k_arm_stow`: a segment sample lies within `segment_radius` of a stow solid.
- `k_arm_gun`: as for firing, against the own hanging gun.
- `k_gun_body`: a gun sample lies inside `B`, the pack included.
- `k_gun_orb`: a gun sample lies inside an orb.
- `k_gun_stow`: a gun sample lies inside a stow solid. Zero margin; touching is allowed (draft).
- `k_gun_gun` (heavy only): a gun sample of a side +1 gun lies inside a hanging side -1 gun, over every pair.
- `k_arm_other` (heavy only): a segment sample of one arm lies within `segment_radius` of the other side's hanging gun of any gun of its set.

Idle-tilt rule: `idleTiltViolations(layout, suit)` checks the `ArmGeometry` clauses (a), (b') and (c) for `layout.idle_tilt_back` on the three-segment `k_idle` arm (segments `{l, l, 400}`), with the 10 mm margins of those clauses.

Hand-held mount violations, `handMountViolations(suit, body, hand, sidearm)`:
- For every carrier class `c` of `k_side_arm`, `k_small`, `k_medium` the suit has and every weapon `w` whose category ranks `<= c` (the set of `firingWeaponPose`'s clearance contract), held at `firingMount(c)` with the candidate offset and the steep standoffs `derivedSteepStandoff` of the candidate.
- At every pitch of the set and at spins 0 and half a barrel step: a gun sample (trigger box excepted when engaged) inside a core-layer part other than the human arm kinds is one violation per `(c, w, pitch)`.

Consistency (L2): `suitArmLayout(suit)` is the table's own layout. For it, the model's drawn arm, hanging box and FK equal `armPose`, `carrierArmPoses` (large arm), `armWeaponBoxPose`, `idleWeaponPose` and `firingWeaponPose` of the model state within 1e-6 mm (Test contract).

### 5. Search (`tools/arm_layout/`)

- `layout_search.hpp/.cpp`, target `//tools/arm_layout:layout_search` (cc_library). Deps: `//src/unbound/animation:arm_layout`, `//src/unbound/animation:thruster_firing` (pack widening check), `//unbound/modelling:suit`, `//unbound/modelling:weapon`.
- `search_main.cpp`, target `//tools/arm_layout:search` (cc_binary). Usage: `bazel run //tools/arm_layout:search -- --suit light|medium|heavy [--verbose]`. It prints:
  - the row's `.arm_root_right`, `.weapon_arm_segment_length`, `.arm_hang`, `.arm_fire_hint`, `.idle_tilt_back`, the five `.firing` entries and (heavy) `.backpack_top_half_right`, as C++ ready to paste;
  - then the firing, hang, idle and hand counts and the scores;
  - with `--verbose`, every remaining violation as `side weapon pitch kind obstacle`.
- Suits run in the order light, medium, heavy. Each later suit reads the earlier suits' results for the growth bound (below), so the binary searches the earlier suits first when asked for a later one.

Firing descent (per suit; per heavy root candidate):
- State `x = (l, right_shoulder.right, .forward, .up, fire_hint.polar, .azimuth)`.
- Objective (lexicographic): (firing violations over both sides, `score_f`), with `score_f = 4 * |2 l - (upper_arm_length + forearm_length)| + 2 * |right_shoulder - row right_shoulder|_1` (mm; L5; moving the sim's firing point costs double).
- Moves, in this order: `l` ±10, ±20, ±40; each firing component ±5, ±10, ±20, ±40; polar, then azimuth ±5, ±15; minus sign first.
- A move is admissible iff:
  - `l` is in [150, 450];
  - the firing offset keeps `up > 0`, `forward > 0` and `|right| < describe(type).radius`;
  - every component stays within 200 mm of the row's;
  - every component's magnitude is `>=` the previous suit's searched value (the growth relation);
  - the hint angles stay in their ranges.
- Descent: evaluate every admissible move. Take the best (ties go to the earliest move). Apply it only if strictly better. Repeat until no move improves.
- An evaluation may stop counting once its count exceeds the current state's.
- Starts (all run; the best final is kept by count, then score, then start order). Every start uses `l0 = round10((upper_arm_length + forearm_length) / 2)` and the row's firing offset:
  - (s1) hint (45, 90);
  - (s2) hint (0, 0);
  - (s3) hint (90, 90);
  - (s4) hint (45, 0).

Hang grid (per suit and root, after the firing descent fixed `l`):
- Every `(a1, a2)` in {0, 5, …, 180}² whose arm alone is clear (no `k_arm_body`, `k_arm_orb` or `k_arm_stow` violation on either side).
- Every `rear_drop` in {-200, -190, …, 1000}.
- Candidates are ordered by `score_h` ascending, then `(a1, a2, rear_drop)` ascending. The first with zero hang violations wins.
- `score_h` = sum over every gun of both sides of: `max(0, top - L.backpack_top) + 2 * max(0, top - describe(type).height) + max(0, L.backpack_bottom - bottom) + (L.backpack_rear - rearmost)`. `top`, `bottom` and `rearmost` are the hanging box's extreme `up`, `up` and `forward` in the body frame. This encodes "low and compact".
- With no valid candidate among the 2000 lowest-score ones (engineering cap), the tool returns the one with the fewest violations among them and reports it.

Idle tilt: the smallest multiple of 5 in [0, 45] with no `idleTiltViolations`.

Heavy root (D7):
- `g0 = round5(shoulder.right / 2)`, with `shoulder` the right `k_shoulder` orb of `suitThrusters(heavy)`.
- Candidates are `g0 + {0, -10, +10, -20, +20, -40, +40}`.
- Each candidate sets `backpack_top_half_right = max(row value, g + k_utility_arm_segment_radius)`. It is admissible only if `thrusterFieldViolations(buildBody(body'), suitThrusters(heavy), 3000 mm)` stays empty (PLAN-thruster-layout B2 with the widened pack).
- The firing descent, hang grid and idle tilt run per admissible candidate.
- The best is kept by (total violations, `score_f + score_h + 2 * |g - g0|`, candidate order).

Hand mounts (per suit, after the arm):
- Greedy descent on `firing[k_hand]`, then on `firing[k_sidearm]`. Moves are ±5, ±10, ±20, ±40 per component. The objective is (`handMountViolations`, L1 distance from the row).
- Admissible iff the existing row relations hold (`hand.right > 0`, `up < 0`, `forward > 0`, `|right| < radius`; `sidearm.forward > hand.forward`, the sidearm's signs) and the growth relation against the previous suit holds.
- The starting row is kept when it already has zero violations (the expected case for light and medium).

API: `searchArmLayout(type) -> ArmSearchResult` with:
- `layout`, `firing` (the five offsets; `k_throw` written as `{}` for the input row);
- `firing_violations`, `hang_violations`, `idle_violations`, `hand_violations`;
- `score_f`, `score_h`.

It is deterministic. Runtime is unconstrained, but it prints progress per start and per root candidate.

### 6. Hand-held keys (animation, `handover_pose.hpp`, `weapon_motion.hpp`, `human_arm_pose.hpp`, `carrier_arm_pose`)

- `SwingKey {k_stow, k_hand_over, k_front_turned, k_hand_back, k_hip_up}`; `k_hip_down` is removed.
- Medium keys equal the small keys except `k_stow` (D8; the medium stow is unchanged).
- New `k_hand_over` sits on the pelvis bone, like the hip keys.
  - Axes: `{forward: -U, up: F, right: R}`. Muzzle down; the top face forward, so the grip and trigger box face back; the right face outward.
  - Placement: with `A = G.handover` (body frame) and `g = weaponGripHalfExtents(w)`:
    - the box's inner (`-right`) face lies on the plane `right = A.right`;
    - its trigger box centre (`weaponTriggerBox` offset `(0, -2g.z/3, -(g.y + 40))` in the weapon frame) lies at `forward = A.forward`, `up = A.up`.
    - So `centre = P(A) + R * x - U * (2 g.z / 3) + F * (g.y + k_weapon_trigger_half_extents.up)`, with `x` the key's half width (folded envelope).
- `derivedHandover(p)` = `(hip_half_width + hip_joint_radius + inflation + k_stow_gap, k_handover_lead, hip_up)`.
  - `k_handover_lead = 50 mm` (engineering: "slighly before body", the grip just ahead of the hip joints' plane).
  - The plane is `derivedSwing`'s, so the gun's inner face clears the drawn hip ball.
  - `derivedSwing` stays for `k_hip_up`.
- Equip (current slot, pair-carried): `blend(S, H, 2t)` for `t <= 1/2`, `blend(H, G, 2t - 1)` after, exactly `G` from `t = 1`.
- Unequip:
  - unchanged structure on the small keys for both classes: `G' → M → B → V → S` at quarters;
  - when `returnsBesideOwnFlank`: `blend(G', H, 2t)` for `t <= 1/2`, then `blend(H, S, 2t - 1)`;
  - the side-arm compressed rule: `blend(G', H, t / a)`, then `blend(H, S, (t - a) / (1 - a))`.
- `currentSlotNeedsHand`: right for `k_small`, `k_medium`, `k_side_arm`; left for `k_large`, `k_arm`.
- `returnsBesideOwnFlank(state, slot)`: `slot` is the previous slot, differs from the current one, is pair-carried, and `currentSlotNeedsHand(state, k_left)`.
- `humanArmPoses`:
  - the `k_medium` switch rule is deleted, and `k_medium` takes the `k_small` rule (right `k_grip` on `grip(H)` at `t = 1/2`);
  - the outgoing-gun rules name only "the gun beside its own flank" (right hand) and "beside the left flank" (left hand, with the `k_outgoing_hand_pass` pass), for both classes.
- `carrierArmPoses`:
  - the pair rules keep their member roles: the front member is the left for the small pair and the right for the medium pair (the medium stow still points right);
  - "meets `k_hip_down` at 1/4" is deleted;
  - every reach statement to `k_hand_over` becomes "measured, not promised (PLAN-utility-arm-layout D4; step 5)".
- `weaponOpenFraction` is unchanged (still folded until `t = 1/2`).

### 7. Simulation

- Values that change: `firing[k_right_shoulder]` (every suit) and on the heavy `firing[k_left_shoulder]`, which also moves the grapple cast origin; `firing[k_throw]` (root and `l`); `firing[k_hand]`/`firing[k_sidearm]` and their derived steep standoffs where the hand search moves them.
- `k_kernel_identity_hash` is updated in one commit whose message is "sim change: arm-gun mounts, throw origin and hand mounts follow the arm layout (PLAN-utility-arm-layout)". Replays recorded before it break (accepted, as in earlier mount changes).
- The `detail::mountPoint`/`detail::weaponPoseAt` refactor (sequencing step 2) must leave the hash unchanged. That proves bit-identity before any value moves.

### 8. Measured, not promised

Doxygen wording is "measured, not promised (PLAN-utility-arm-layout; restored in PLAN-arm-weapon-ready)" for the motion items and "(…; step 5)" for the carrier and human-arm items. Values go in the run log and the table below.

- Arm-gun and grapple mid-draw: gun clearance, no-snap, body clearance (`armPose`, `carrierArmPoses`), and the grapple's no-sample-in-body measurement.
- Carrier-pair reach to the new `k_hand_over` and the stow at rest. Human right-hand reach to `grip(H)` and to moved hand mounts.
- Side arms in the arm slot (L8).
- Everything is measured on the PLAN-weapon-arm-rails conditions (yaw 0 in the old frame or the model frame, the target 10 m out, `tau = k/100`).

Measured (filled by the coder):

| Item | Suit | Measured |
|---|---|---|

### 9. Utility keyframes

- The three-segment keyframes keep their directions; their roots and lengths change. Their tested promises are re-run: throw-swing body clearance and the release outside the capsule; hold-in-view inside the first-person frame and the held deployable out of the body; flag-carry clearance.
- A failing promise whose constant documents its own derivation rule (`k_arm_throw_tilt_deg`, `k_arm_release_lean_deg`, `k_arm_hold_in_view_*`) is re-derived by that rule with a throwaway probe. The probe and the new value go in the run log.
- If no value of the rule's documented range satisfies it, that is stop condition (5).

### 10. Scene shots (art critic; `tools/scene_viewer/scenes/`, `--size 1280x720` only; STATUS "Scene viewer" rule: 3D scenes without HUD at 720p)

Loadouts:
- light `melee,pistol,chaingun_s,none,none,railgun`;
- medium `melee,pistol,chaingun_s,disc_launcher_m,none,railgun`;
- heavy `melee,shotgun,chaingun_s,disc_launcher_m,mortar,railgun` (`capacityHolds` passes).

Output under `generated/sv/utility-arm-layout/<script>/<suit>/`.

| Script | What | Settings |
|---|---|---|
| `arm_layout_a_hang.sh` | Every suit at rest: stows, hanging arm gun(s), resting arm(s) | `--arm-item weapon`, cameras `back`, `side`, `front`, `--distance 2500`, `--at 100`; plus the same per suit with `--arm-item grapple` |
| `arm_layout_b_fire.sh` | Settled arm-gun firing poses across the pitch range | `--arm-item weapon`, `--do "switch:5@0,look:0,<p>@600"`, `<p>` in -89, -45, 0, 45, 89, `--at 1400`, cameras `side` and `front`; heavy also `switch:4@0` (the mortar on the left arm) |
| `arm_layout_c_handover.sh` | The new hand-over key | `--do "switch:2@0"` and `"switch:3@0"` (medium, heavy) at `--at 75` (half of the 150 ms switch), cameras `front`, `side` |

### Public API sketch

```cpp
// unbound/modelling/weapon/weapon_geometry.hpp
/// \brief ... `k_railgun` (60, 400, 60): 80 cm long (developer 2026-10-05, PLAN-utility-arm-layout D5) ...
[[nodiscard]] constexpr FrameOffsetMm weaponBoxHalfExtents(weapon::WeaponType type);

// unbound/modelling/suit/suit_geometry.hpp
/// \brief The hanging weapon arm's rest pose and gun height (PLAN-utility-arm-layout): segments 1
///   and 2 point along `(0, -sin a, cos a)` in the body frame for `a = segment1_back`,
///   `segment2_back` (0 straight up, 90 straight back, 180 straight down); the hanging gun's rear
///   (lower) face sits `rear_drop` below the claw anchor unless the rail's slide limit clamps it.
struct ArmHang { DegreeI32 segment1_back; DegreeI32 segment2_back; MilliMeterI32 rear_drop;
                 constexpr bool operator==(ArmHang const&) const = default; };

/// \brief The drawn weapon arm's elbow hint in the chest frame: polar angle `polar` from chest up
///   and azimuth `azimuth` from chest forward toward the arm's own side (right for the utility
///   arm, left for the heavy's twin), degrees.
struct ArmFireHint { DegreeI32 polar; DegreeI32 azimuth;
                     constexpr bool operator==(ArmFireHint const&) const = default; };

/// \brief The utility arm's hand (third) segment, every suit (the former 400 mm; PLAN-utility-arm-layout L3).
inline constexpr MilliMeterI32 k_utility_arm_hand_segment_length = 400 * mm;

/// \brief How far ahead of the hip joints' plane the hand-over key holds the grip
///   (engineering, draft "slighly before body").
inline constexpr MilliMeterI32 k_handover_lead = 50 * mm;

/// \brief The fling-end tip relative to the arm root at level aim for weapon-arm segments of
///   length `l`: `(round(2l sin 35deg), k_utility_arm_hand_segment_length + round(2l cos 35deg sin
///   10deg), round(2l cos 35deg cos 10deg))` mm (35 deg = `k_arm_throw_tilt_deg`, 10 deg =
///   `k_arm_release_lean_deg`). At `l = 200` mm: (229, 457, 323). Pure, constexpr.
/// \pre `l > 0`.
[[nodiscard]] constexpr FrameOffsetMm derivedArmReleaseOffset(MilliMeterI32 l);

/// \brief The utility-arm root of `p`: `(root_right, bodyLandmarks(p).backpack_rear,
///   bodyLandmarks(p).backpack_top)`, the pack's top rear edge, `root_right` right of centre
///   (0 on the light and medium; searched on the heavy, D7). Pure.
[[nodiscard]] constexpr FrameOffsetMm derivedArmRoot(BodyProportions const& p,
                                                     MilliMeterI32 root_right);

/// \brief The throw release point in the aim frame of an arm rooted at `root` with release
///   offset `release`: `root + release - (0, 0, eye_height)`. Pure.
[[nodiscard]] constexpr FrameOffsetMm derivedThrowOffset(FrameOffsetMm root, FrameOffsetMm release,
                                                         MilliMeterI32 eye_height);

/// \brief The hand-over anchor of `p`: `(hip_half_width + hip_joint_radius + inflation +
///   k_stow_gap, k_handover_lead, hip_up)`, body frame: the plane the hand-over gun's inner face
///   lies on (`derivedSwing`'s) and, on it, where its trigger box centre sits. Pure.
[[nodiscard]] constexpr FrameOffsetMm derivedHandover(BodyProportions const& p);

/// \brief (changed) The carrier arms; the large arm, when `capacity.large > 0`, is
///   `{mirroredAcrossRight(arm_root), k_carrier_large_segment_count, l, k_utility_arm_segment_radius}`.
///   The pairs as before. Pure. \pre `l > 0`.
[[nodiscard]] constexpr CarrierArms derivedCarrierArms(BodyProportions const& p,
    suit::WeaponCapacity const& capacity, std::array<MilliMeterI32, 3> const& lengths,
    FrameOffsetMm arm_root, MilliMeterI32 l);

// src/unbound/physics/weapon_pose.hpp
namespace detail {
/// \brief The mount point for feet `feet`, aim `aim_dir`, offset `offset` (aim frame), eye height
///   `eye_height`, shoulder height `shoulder_up` and standoff `steep`: exactly `firingPoint`'s
///   non-throw formula (`firingPoint` calls it; bit-identical). Pure. \pre `aim_dir` unit.
[[nodiscard]] Vec3<Length> mountPoint(Vec3<Length> const& feet, Vec3<double> const& aim_dir,
    FrameOffsetMm offset, MilliMeterF64 eye_height, MilliMeterF64 shoulder_up, SteepStandoff steep);
/// \brief The box of weapon `w` whose muzzle anchor sits on `firing` for `aim`: exactly
///   `firingWeaponPose`'s construction after its firing point (it calls this; bit-identical).
///   \pre `aim.frame` unit.
[[nodiscard]] WeaponBoxPose weaponPoseAt(Vec3<Length> const& firing, WeaponAim const& aim,
                                         weapon::WeaponType w);
/// \brief The grapple launcher's box with its muzzle end on `firing` (the factored
///   `grappleLauncherHeldPose`; bit-identical). \pre `aim.frame` unit.
[[nodiscard]] WeaponBoxPose grappleBoxAt(Vec3<Length> const& firing, WeaponAim const& aim);
}  // namespace detail

// src/unbound/animation/arm_rig.hpp
/// \brief (changed) `k_weapon_idle`: segment 1 `(0, -sin a1, cos a1)`, segment 2 `(0, -sin a2,
///   cos a2)` (`a1`, `a2` = `suitGeometry(suit).arm.hang`'s angles), `segment[2] = (0, 0, 1)` on
///   both sides; `k_weapon_fire` no longer exists. Other keyframes unchanged.
[[nodiscard]] ArmDirections armKeyframeDirections(ArmKeyframe keyframe, suit::SuitType suit, double side);

/// \brief The slide at which the claws hold a hanging gun of half extents `half_extents` on
///   `rail` so that its rear face lies `rear_drop` below the claw anchor: `clamp(rear_drop -
///   half_extents.z - o.z, -L, L)` (`o = weaponFrameVec(rail.offset)`, `L = railSlideLimit(rail)`).
///   Pure. \pre as `railSlideLimit`; `half_extents.z > 0`.
[[nodiscard]] Length railHangSlide(WeaponPart const& rail, Vec3<Length> const& half_extents,
                                   MilliMeterI32 rear_drop);

/// \brief The gun hanging muzzle up from claws at `slide`, the claw anchor on `effector`:
///   `forward = chest.up`, `up = -chest.forward`, `right = chest.right`, half extents
///   `half_extents`, centre such that `railClawAnchor(result, rail, slide)` equals `effector`
///   within 1e-9 mm. Axes unit, orthogonal, `up == cross(right, forward)`. Pure.
/// \pre `chest` axes unit and orthogonal; `half_extents` all > 0; as `railClawAnchor`.
[[nodiscard]] WeaponBoxPose hangingWeaponBox(Vec3<Length> const& effector, BoneFrame const& chest,
    Vec3<Length> const& half_extents, WeaponPart const& rail, Length slide);

/// \brief (changed signature) The weapon `type` hanging idle from the weapon arm on `side`:
///   `hangingWeaponBox(E, Q, h, rail, railHangSlide(rail, h, arm.hang.rear_drop))` with `Q` the
///   chest of `torsoSkeletonPose(state, aim_frame, motion)`, `E` the effector of
///   `armForward(weaponArmRoot(...), Q, armKeyframeDirections(k_weapon_idle, suit, side), {l, l}, 2)`,
///   `h = weaponFrameVec(k_grapple_launcher_half_extents)` for `k_grapple`, else
///   `weaponFrameVec(weaponFoldedHalfExtents(type))`, `rail = *weaponRail(type, side > 0 ? k_arm :
///   k_large)`. Muzzle up on both sides. Rides on the chest (as before). Pure.
/// \pre as `weaponArmRoot`; `weaponRail(type, ...)` engaged.
[[nodiscard]] WeaponBoxPose hangingWeaponPose(PlayerState const& state, Vec3<double> const& aim_frame,
    double side, weapon::WeaponType type, BodyMotion const& motion = {});

// src/unbound/animation/rail_arm.hpp
/// \brief The comfortable reach interval of slides on `rail` of the gun posed as `box` from
///   `root`: `{g in [-L, L] : |railClawAnchor(box, rail, g) - root| <= comfort}` as `{low, high}`
///   (closed form; `nullopt` when empty). Pure. \pre `comfort > 0`; as `railClawAnchor`.
[[nodiscard]] std::optional<RailReach> railReachInterval(Vec3<Length> const& root, Length comfort,
    WeaponBoxPose const& box, WeaponPart const& rail);

/// \brief The drawn slide: the midpoint `(low + high) / 2` of `railReachInterval`, or, when it is
///   empty, `clamp(dot(root - railClawAnchor(box, rail, 0), box.forward), -L, L)` (the slide
///   nearest the root). Continuous in `box` wherever the interval is non-empty. Pure.
/// \pre as `railReachInterval`.
[[nodiscard]] Length railReachSlide(Vec3<Length> const& root, Length comfort,
                                    WeaponBoxPose const& box, WeaponPart const& rail);

/// \brief The suit's drawn elbow hint for `side`: `boneDirection(chest, (side * sin(polar) *
///   sin(azimuth), sin(polar) * cos(azimuth), cos(polar)))`. Unit. Pure.
/// \pre `chest` orthonormal; `side` +1 or -1.
[[nodiscard]] Vec3<double> railArmFireHint(BoneFrame const& chest, ArmFireHint hint, double side);

/// \brief The two-segment weapon arm from `root` with segments `l1`, `l2` and elbow hint `hint`
///   clamping `rail` of `box` at preferred slide `preferred`: exactly today's `railArmPose` rule
///   after its root and hint (reach interval `I` with `c = (1 - k_rail_arm_soft_reach_band)(l1 +
///   l2)`, slide `clamp(preferred, I)`, the soft band when `I` is empty, `solveTwoBone`). Pure,
///   deterministic. \pre `l1, l2 > 0`; `hint` unit; as `railClawAnchor`.
[[nodiscard]] RailArmPose railArmSolve(Vec3<Length> const& root, Length l1, Length l2,
    Vec3<double> const& hint, WeaponBoxPose const& box, WeaponPart const& rail, Length preferred);

/// \brief (changed) `railArmSolve(weaponArmRoot(state, aim_frame, side, motion), l, l,
///   railArmFireHint(Q, suitGeometry(suit).arm.fire_hint, side), box, rail, preferred)`.
[[nodiscard]] RailArmPose railArmPose(PlayerState const& state, Vec3<double> const& aim_frame,
    double side, WeaponBoxPose const& box, WeaponPart const& rail, Length preferred,
    BodyMotion const& motion = {});

// src/unbound/animation/arm_layout.hpp  (new target :arm_layout)
/// \brief One candidate arm layout of a suit (PLAN-utility-arm-layout Design §4).
struct ArmLayout { BodyProportions body; FrameOffsetMm root; MilliMeterI32 segment_length;
                   ArmFireHint fire_hint; ArmHang hang; DegreeI32 idle_tilt_back;
                   FrameOffsetMm right_shoulder; };

/// \brief The table's own layout of `suit`: its body proportions, `arm.root`, `l =
///   arm.segment_lengths[0]`, `arm.fire_hint`, `arm.hang`, `arm.idle_tilt_back`,
///   `firingOffset(suit, k_right_shoulder)`. \pre `suit` valid.
[[nodiscard]] ArmLayout suitArmLayout(suit::SuitType suit);

/// \brief The pitches (degrees) every layout promise quantifies over: -89, -85, -80, ..., 80,
///   85, 89 (37 values, ascending).
inline constexpr std::array<I32, 37> k_arm_layout_pitches = /* ... */;

/// \brief The smallest angle (degrees) the drawn arm's hint keeps from its root-to-target chord.
inline constexpr double k_arm_hint_chord_min_deg = 20.0;

/// \brief The arm guns the promises cover on `side`: +1 `k_railgun`, `k_grapple` and every
///   `k_small` weapon except `k_ball_launcher`; -1 (only when `describe(suit).capacity.large >
///   0`, else empty) every `k_large` and every `k_medium` weapon; table order, no duplicates.
///   Side arms are never in it (draft: postponed). \pre `suit` valid; `side` +1 or -1.
[[nodiscard]] std::span<weapon::WeaponType const> armGunSet(suit::SuitType suit, double side);

/// \brief What a layout violation is (Design §4).
enum class ArmViolationKind : U8 { k_unreached, k_hint_chord, k_arm_body, k_arm_orb, k_arm_gun,
    k_arm_stow, k_arm_other, k_gun_body, k_gun_orb, k_gun_stow, k_gun_gun, k_idle };

/// \brief One violation: side (+1/-1), gun, pitch (degrees; 0 for rest checks), kind, and the
///   index of the first obstacle hit in its solid list (body part index, orb index, stow weapon
///   index, other gun's index in its set; 0 when none applies). Totally ordered by
///   `(side, weapon, pitch, kind, obstacle)`.
struct ArmViolation { I32 side; weapon::WeaponType weapon; I32 pitch_deg; ArmViolationKind kind;
                      std::size_t obstacle; auto operator<=>(ArmViolation const&) const = default; };

/// \brief The drawn weapon arm and held gun of `layout` at pitch `pitch_deg`, gun `w`, side
///   `side`, in the model frame (Design §4 "Drawn pose"). \pre `w` in `armGunSet(suit, side)`.
struct ArmLayoutDrawn { WeaponBoxPose held; RailArmPose arm; Vec3<double> hint; };
[[nodiscard]] ArmLayoutDrawn armLayoutDrawn(ArmLayout const& layout, suit::SuitType suit,
                                            weapon::WeaponType w, double side, double pitch_deg);

/// \brief The hanging weapon arm (FK of `layout.hang`) and gun `w` on `side` at rest, model frame.
struct ArmLayoutHang { std::array<Vec3<Length>, 3> joint; WeaponBoxPose gun; };
[[nodiscard]] ArmLayoutHang armLayoutHang(ArmLayout const& layout, suit::SuitType suit,
                                          weapon::WeaponType w, double side);

/// \brief Every firing violation of `layout` over both sides' gun sets and `k_arm_layout_pitches`,
///   one per `(side, gun, pitch, kind)` with the first obstacle in solid order, sorted. Empty means
///   every covered arm gun has a clip-free, reached firing pose at every pitch of the set (A3).
///   Pure, deterministic. \pre `suit` valid; `layout.segment_length > 0`.
[[nodiscard]] std::vector<ArmViolation> armFiringViolations(ArmLayout const& layout, suit::SuitType suit);

/// \brief Every hang violation of `layout` (Design §4 "Hang violations"), one per `(side, gun,
///   kind, obstacle)`, pitch 0, sorted. Empty means every covered gun hangs clear (A4). Pure.
/// \pre as `armFiringViolations`.
[[nodiscard]] std::vector<ArmViolation> armHangViolations(ArmLayout const& layout, suit::SuitType suit);

/// \brief The idle three-segment utility arm's violations of `ArmGeometry`'s clauses (a), (b'),
///   (c) at `layout.idle_tilt_back` (kind `k_idle`, obstacle the stow or gun index). Pure.
[[nodiscard]] std::vector<ArmViolation> idleTiltViolations(ArmLayout const& layout, suit::SuitType suit);

/// \brief One hand-held clearance failure: carrier class, weapon, pitch.
struct HandMountViolation { weapon::WeaponCategoryType carrier; weapon::WeaponType weapon;
                            I32 pitch_deg; auto operator<=>(HandMountViolation const&) const = default; };

/// \brief Every `(carrier, weapon, pitch)` at which a hand-held gun held at `firingMount(carrier)`
///   with offsets `hand`, `sidearm` (and the steep standoffs `derivedSteepStandoff` of `body`)
///   puts a sample of a part (its trigger box excepted when engaged), at spin 0 or half a barrel
///   step, inside a core-layer part of `buildCoreBody(body)` other than the human arm kinds, over
///   `k_arm_layout_pitches` and the clearance-contract set of `firingWeaponPose`. Sorted. Pure.
/// \pre `suit` valid.
[[nodiscard]] std::vector<HandMountViolation> handMountViolations(suit::SuitType suit,
    BodyProportions const& body, FrameOffsetMm hand, FrameOffsetMm sidearm);

// src/unbound/animation/handover_pose.hpp
/// \brief The named boxes of a pair-carried gun's switch path: `k_stow` flat across the back,
///   `k_hand_over` muzzle down beside the right hip where the right hand takes it, `k_front_turned`,
///   `k_hand_back`, `k_hip_up` (the left-flank return). Medium keys equal small keys but `k_stow`.
enum class SwingKey : std::uint8_t { k_stow, k_hand_over, k_front_turned, k_hand_back, k_hip_up };
/// \brief (changed) ... `k_hand_over`: `{-U, F, R}` on the pelvis, inner face on `right =
///   G.handover.right`, trigger box centre at `(G.handover.forward, G.handover.up)` ... (Design §6).
[[nodiscard]] WeaponBoxPose swingKeyframe(PlayerState const& state, WeaponAim const& aim,
    InventorySlot slot, SwingKey key, BodyMotion const& motion = {});
// currentSlotNeedsHand, returnsBesideOwnFlank, unequipSwingPose: changed as Design §6, each
// Doxygen stating the new rule per carrier class.

// tools/arm_layout/layout_search.hpp
/// \brief A searched layout with its firing offsets and remaining counts and scores.
struct ArmSearchResult { ArmLayout layout; std::array<FrameOffsetMm, 5> firing;
    std::size_t firing_violations, hang_violations, idle_violations, hand_violations;
    I64 score_f, score_h; };
/// \brief `score_f` of Design §5 for `layout` of `type` against its row. \pre `type` valid.
[[nodiscard]] I64 firingScore(suit::SuitType type, ArmLayout const& layout);
/// \brief `score_h` of Design §5. \pre `type` valid.
[[nodiscard]] I64 hangScore(suit::SuitType type, ArmLayout const& layout);
/// \brief The search of Design §5 for `type` (earlier suits searched first for the growth
///   bound). Every visited state is admissible; the counts are the documented recounts of the
///   result (`firing_violations == armFiringViolations(result.layout, type).size()`, likewise
///   hang, idle, hand); `firing[k_left_shoulder]` is the mirror of `firing[k_right_shoulder]` on
///   the heavy and the row's elsewhere; `firing[k_throw]` is `{}`; every body field but the heavy's
///   `backpack_top_half_right` equals the row's. Deterministic. \pre `type` valid.
[[nodiscard]] ArmSearchResult searchArmLayout(suit::SuitType type);
```

## Acceptance criteria

Each holds for every suit, and on the heavy for both sides.

- A1 The railgun is 80 cm long (`weaponBoxHalfExtents(k_railgun).forward == 400 mm`). No sim value moves because of it (the hash is unchanged by that commit).
- A2 The arm data is the tool's output, or a logged hand edit of it. Specifically:
  - `arm_root_right` (0 on light and medium);
  - `l`, the hang, the fire hint and `idle_tilt_back`;
  - the four firing offsets;
  - the heavy's `backpack_top_half_right`.
  The relations of Design §2 are static_asserted. The large arm is the mirror twin.
- A3 `armFiringViolations(suitArmLayout(suit), suit)` is empty: asserted.
- A4 `armHangViolations(suitArmLayout(suit), suit)` is empty: asserted.
- A5 `idleTiltViolations(suitArmLayout(suit), suit)` is empty, and `idle_tilt_back` is the smallest such multiple of 5 in [0, 45]: asserted.
- A6 Drawn continuity: for every gun of `armGunSet` and every whole-degree pitch from -89 to +88, each segment's direction of `armLayoutDrawn` at `p` and `p + 1` differs by at most 10 degrees: asserted.
- A7 Consistency: for the table's layout, the model's drawn arm and gun equal `armPose`/`carrierArmPoses` and `armWeaponBoxPose`/`firingWeaponPose` at a settled draw. Its hang equals the arm at rest and `armWeaponBoxPose`/`idleWeaponPose`. Both within 1e-6 mm, on the model state at every pitch of the set: asserted.
- A8 PLAN-thruster-layout's B2 (strict fields empty) and B3 (coverage) still hold on the heavy with its widened pack.
- A9 `handMountViolations(suit, row body, firing[k_hand], firing[k_sidearm])` is empty: asserted. This restores `firingWeaponPose`'s clearance contract, now on the core layer (L4); its Doxygen says so.
- A10 The hand-over key, the equip and unequip paths, `currentSlotNeedsHand`, `returnsBesideOwnFlank` and the human-arm switch rules are as Design §6. `SwingKey::k_hip_down` no longer exists. At rest, every hand-held gun of the stow set placed at `k_hand_over` has no sample inside a drawn-layer part (human arm kinds excluded): asserted.
- A11 Simulation:
  - `k_kernel_identity_hash` changes exactly once, in the commit named in Design §7;
  - the refactor commit (sequencing step 2) leaves it unchanged;
  - no other physics test is edited except tests whose subject is a moved mount value (rewritten to relations).
- A12 Every item of Design §8 is in the "Measured" table with its value, and its Doxygen carries the documented wording. Nothing else is demoted.
- A13 `tools/run_tests.sh`, `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check` pass. The three scripts of Design §10 run at 1280×720 into `generated/sv/utility-arm-layout/`.

## Test contract

Never pin a searched value: `l`, the hang angles or drop, the hint, the firing offsets, `idle_tilt_back`, the heavy root or the pack width. Never pin a step size or start order beyond determinism, the 2000 cap or run time. Pin relations, predicates and the documented formulas. Pin the railgun's 400 mm half length (the developer's number), `k_handover_lead`, `k_arm_hint_chord_min_deg` and the pitch set (documented contracts).

- `derivedArmReleaseOffset`:
  - equals the documented formula for `l` = 150, 200, 450;
  - at `l = 200` it is (229, 457, 323);
  - `right` and `up` are strictly increasing in `l`, and `forward - 400` is non-decreasing.
- `derivedArmRoot`: equals its formula for `root_right` = 0 and > 0. The row relations of Design §2 hold for every suit. On the heavy the root lies on the pack's top (`root.right + 35 <= backpack_top_half_right`).
- `derivedThrowOffset`: equals its formula, and `firing[k_throw]` of every row equals it.
- `derivedCarrierArms`: the large arm root is the mirror of the arm root, with length `l` and radius 35. On a suit with no large carrier it is absent. The pairs are unchanged against a hand-made `p`.
- `derivedHandover`: equals its formula; its `right` equals `derivedSwing(p).right`.
- `armKeyframeDirections(k_weapon_idle)`: unit; `x == 0`; segment 3 is `(0, 0, 1)` on both sides; the segments match the row's angles. Left equals right (x negated, and x is 0).
- `railHangSlide`: equals its formula unclamped, and is clamped at both limits (hand-made rail). For an unclamped slide, the gun of `hangingWeaponBox` has its rear face `rear_drop` below the effector (1e-9 mm).
- `hangingWeaponBox`:
  - the anchor is on the effector (1e-9 mm);
  - the axes are as documented, unit and right-handed;
  - it is rigid under a rotated `chest`.
- `hangingWeaponPose`:
  - equals `hangingWeaponBox` of its documented inputs;
  - muzzle up on both sides;
  - the grapple uses the launcher extents;
  - it rides the chest (the motion rule kept).
- `railReachInterval`:
  - every slide in the interval is within `comfort`;
  - just outside it, beyond `comfort` (or at a limit);
  - empty when the rail is out of reach;
  - a single point when tangent;
  - cut to `[-L, L]`.
- `railReachSlide`: the midpoint when non-empty, the nearest slide when empty. It is continuous for a box moved continuously while the interval stays non-empty (sampled).
- `railArmSolve`: today's `railArmPose` tests move here (reach, soft band, elbow side, exact lengths). `railArmPose` equals `railArmSolve` of its documented arguments.
- `railArmFireHint`: unit; the documented components for (0, ·) = up, (90, 0) = forward, (90, 90) = the arm's side; mirrored for side -1.
- `detail::mountPoint`, `detail::weaponPoseAt`, `detail::grappleBoxAt`: equal `firingPoint`, `firingWeaponPose` and `grappleLauncherHeldPose` bit for bit on sampled states (every suit, mount, pitch of the set, three yaws).
- `armGunSet`: as documented per suit and side; no side arm; side -1 is empty on the light and medium.
- `armLayoutDrawn`, `armLayoutHang`: A7 consistency. In addition:
  - the drawn slide is the reach midpoint when it is reached;
  - the hang's gun anchor is on the FK effector.
- `armFiringViolations`, `armHangViolations`, `idleTiltViolations`:
  - Rows: A3, A4 and A5 are asserted empty for every suit.
  - Hand-made breaks that each give at least one violation of the named kind:
    - a layout with `l = 150` and the gun far forward gives `k_unreached`;
    - a hint parallel to a chord gives `k_hint_chord`;
    - a hang angle pair that drives segment 2 into the pack's top gives `k_arm_body`;
    - a `rear_drop` that sinks the railgun into a stow gives `k_gun_stow`;
    - on the heavy, a root moved to the centre gives `k_gun_gun`.
  - Sorted, deterministic.
- `handMountViolations`:
  - empty on every row (A9);
  - a hand offset moved 200 mm back gives violations;
  - sorted.
- `swingKeyframe(k_hand_over)`:
  - the axes are as documented;
  - the inner face lies on `G.handover.right`;
  - the trigger box centre is at `(G.handover.forward, G.handover.up)`;
  - the medium key equals the small key's construction with the medium gun's extents;
  - it rides the pelvis;
  - A10's rest clearance.
- `weaponBoxPoses` equip: `S` at `t = 0`, `H` at `t = 1/2` (1e-9), `G` from `t = 1`, for small and medium. Unequip: `M`, `B`, `V` at quarters for both classes.
- `returnsBesideOwnFlank`: the backwards path through `H`.
- `currentSlotNeedsHand`, `returnsBesideOwnFlank`: the truth table per incoming and outgoing class of Design §6.
- `humanArmPoses`: for a medium current slot the right `k_grip` reaches `grip(H)` at `t = 1/2` as the small rule (the wrist target equals it; reach measured). There is no left catch.
- `searchArmLayout`:
  - deterministic (two calls equal);
  - the documented recounts;
  - admissible (Design §2 relations, the growth relation, the heavy mirror);
  - the counts are not above the row's own layout's counts at the start;
  - `firingScore` and `hangScore` equal their formulas on hand-made layouts. A firing-offset move by `Δ` on one component changes `firingScore` by `2 |Δ|`, and a length move by `Δl` changes the length term by `4 · 2 |Δl|` while `2 l` stays on one side of `upper_arm_length + forearm_length`.
  - The light run is required in the test (may be `size = "large"`); medium and heavy are covered by A3 to A5 on the rows.
- Smoke: a `stepWorld` scenario (as the existing render-sim smokes) with one agent per suit.
  - Each agent draws its arm gun (switch to the arm slot), looks from -89 to +89 over 2 s and stows again; the heavy also draws the large slot.
  - Every frame's `armPose`, `carrierArmPoses` and `weaponBoxPoses` are finite, and every segment length is exact (1e-9 relative).
  - On every settled-draw frame, each weapon arm's effector is within 1e-6 mm of `railClawAnchor` of its drawn gun at the reach midpoint (`railReachSlide`).
- Must not be tested:
  - the searched values;
  - the mid-draw path (plan 3b);
  - carrier-pair and human-arm reach to the new keys and mounts (measured, step 5);
  - side arms in the arm slot.

## Playtest steps

Settings: `./play --host`, map `testbed`, `suit_model = body`, third person, a second client watching. Each suit with the loadouts of Design §10, at 1280×720.

1. Stand still with the arm gun stowed. Orbit the camera (back, side, front).
   - Correct: the arm gun stands muzzle up behind the pack, clear of the stows, the head, the orbs and (heavy) the other hanging gun. The arm rests clear of everything. The railgun is visibly shorter than before.
   - Wrong: a gun or arm inside the pack, a stow, an orb or the helmet; a gun floating off the claws.
   - Over-corrected: the gun hangs so far back or high that it reads as detached.
2. Draw the arm gun (arm slot) and look slowly from straight down to straight up. On the heavy, also the large slot.
   - Correct: the arm holds the gun's rail at every pitch. At straight down the arm reaches around the head and the gun points down in front. Nothing passes through the body or head. The elbow never flips between pitches.
   - Wrong: claws off the rail, the gun through the chest or helmet, an elbow jump.
   - Not judged here: the motion while drawing (plan 3b).
3. Switch to the small gun, then the medium gun (medium, heavy). Watch the right hip at the middle of the switch.
   - Correct: the gun hangs muzzle down beside the right hip, the grip toward the back, slightly ahead of the hip, outside the thigh.
   - Wrong: the gun inside the thigh or hip; the medium gun still going to the left flank.
   - Not judged here: whether the hand reaches it naturally (step 5).
4. Heavy only: fire the chaingun M and the impaler L at steep up and down aims.
   - Correct: no gun part enters the torso.

## Sequencing

1. **Railgun (green).** `weaponBoxHalfExtents(k_railgun)` to 400 mm, Doxygen, tests. The hash must stay unchanged.
2. **Refactors, no behaviour change (green).**
   - `detail::mountPoint`, `detail::weaponPoseAt` and `detail::grappleBoxAt` (physics), with `firingPoint`, `firingWeaponPose` and `grappleLauncherHeldPose` calling them.
   - `railReachInterval`, `railArmSolve` (rail_arm) with `railArmPose` calling it.
   - Equality tests. `kernel_identity_test` must pass unchanged.
3. **Hand-held keys and switch rules (green; parallel-safe with steps 4–5 inside this branch).** Design §6 in `suit_geometry.hpp` (`derivedHandover`, `k_handover_lead`), `handover_pose.hpp`, `weapon_motion.hpp`, `human_arm_pose.hpp`, `carrier_arm_pose`, with tests rewritten to the new rules and the measured items logged. No sim value changes.
4. **Arm data with placeholder values (green, no sim change).**
   - Design §2 fields and derivations, filled so nothing simulated moves:
     - `l = 200`;
     - the heavy's `arm_root_right` = its current derived value (`backpack_top_half_right * 4 / 5`, written as the literal);
     - hint (150, 90), today's β 30;
     - hang (`idle_tilt_back`, 90, 0);
     - every firing offset unchanged. The heavy's left-shoulder mirror value and its static_assert (Design §2) are added in step 7, because the mirror moves a sim value.
   - Design §3 (muzzle-up hang, reach-midpoint drawn slide, fire hint, exact settled ends).
   - Tests of the changed contracts rewritten; the mid-draw items measured (Design §8).
   - The scene pictures change here; that is expected.
5. **Layout model (green).** `:arm_layout` with the predicates, `armGunSet`, the pitch set, A7's consistency test, and a measured test that logs the placeholder rows' violation counts (asserting only that they are finite).
6. **Search tool (green).** `layout_search`, `search`, BUILD files, the library test (light). Run `bazel run //tools/arm_layout:search -- --suit light|medium|heavy --verbose` and save the outputs in the run log.
7. **Rows (sim change).**
   - Paste each suit's result (Design §2 fields, the firing offsets, the heavy pack width, the heavy left-shoulder mirror).
   - Re-run the §9 utility promises and re-derive per §9 if needed.
   - Update `k_kernel_identity_hash` in its own commit (Design §7).
8. **Assertions (green).** A3, A4, A5, A6 and A9 as assertions, replacing step 5's measurement. A8 re-run.
9. **Pictures.** The three scripts of Design §10 at 1280×720 into `generated/sv/utility-arm-layout/` for the art critic.

Steps 1, 2 and 3 are independent of each other; step 4 needs step 2, step 5 needs step 4, steps 6–8 follow in order. The plan cannot run in parallel with any plan touching `unbound/modelling/suit/`, `src/unbound/animation/{arm_*,rail_arm,carrier_arm_pose,handover_pose,weapon_motion,human_arm_pose}` or `src/unbound/physics/weapon_pose.hpp`. It runs after PLAN-thruster-layout is merged.

Stop conditions (stop, commit the WIP on the branch, report to the orchestrator, who forwards it to the developer):
- (1) For some suit the best firing result still has violations, or A6 (drawn continuity) fails on the searched row. Paste it anyway, mark A3 as measured for that suit only, run `arm_layout_b_fire.sh` for it, and report the `--verbose` list grouped by (side, kind, gun, pitch range) with the picture paths. The developer decides whether the arm may adapt (D2: "if not, we might have to adapt").
- (2) No hang candidate is valid. Report the best candidate's violations grouped by kind and obstacle, with `arm_layout_a_hang.sh` pictures.
- (3) On the heavy, no root candidate keeps PLAN-thruster-layout's strict fields with the pack widened.
- (4) The hand-mount search keeps violations on some suit. Report the (class, weapon, pitch) list.
- (5) A §9 utility promise cannot be restored by its own rule, or any test outside the families named in this plan fails: sim (other than the named values and the hash), net, replay, body-motion promises A–G, thruster fields or coverage.

## Out of scope / follow-ups

- Plan 3b (PLAN-arm-weapon-ready): the arm-driven ready/stow with the rail glide, no clip and no snap mid-draw, and the ready-sweep shots at aims straight down, level and straight up.
- Step 4: high-detail meshes of the arms, claws and the pack integration around the new bases.
- Step 5: the carrier pairs, the human-arm reach to the hand-over key and to moved hand mounts, side arms in the utility arm's end effector.
- If the developer accepts a residual after a stop: per-gun exceptions in `armGunSet` (not designed here).
- ISSUES "Weapon-arm-rails leftovers" (g) (drawn guns over the nameplate) is a HUD layering question, untouched.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source:
  - developer: 80 cm, the centre-to-centre heavy guess;
  - concept row: arm length;
  - engineering: 50 mm lead, 20° chord angle, pitch set, search ranges, steps, weights, the 2000 cap;
  - inherited: 400 mm hand segment, 35 mm radius, 0.05 band, the 10 mm idle margins.
- [x] No new dependency edge violates MAP.md:
  - `animation:arm_layout` → animation, physics:types, modelling;
  - `tools/arm_layout` → animation, modelling;
  - tools sit above every module.
- [x] Simulation invariants hold: `stepWorld` untouched except the documented offsets; the refactor proven bit-identical by the unchanged hash; one hash commit.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
