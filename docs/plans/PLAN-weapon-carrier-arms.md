# PLAN-weapon-carrier-arms: robotic carrier arms, rest positions on the back and forearms, a normal-sized utility arm

Status: ready (starts after `PLAN-held-weapon-poses` merges; it builds on `carrierClass`, `humanArmPoses`, `solveTwoBone` and the posed body)
High pair: yes (a sim change: the throw/flag release point moves; plus a new pose layer every renderer's attachments read, and rule-based retuning of utility-arm keyframes)
Backlog source: `docs/backlog/weapons_are_held_and_stowed.md` (part 2 of 2). Verbatim lines this plan answers:
```
This plan will encompass finding the "final" positions, i.e., fireing positions, and resting positions for all equipped weapons.
When idle, the weapons are held by auxilliary arms (one pair per slot) that originate in the back of the armor (jetpack rucksack), these can also be modelled as thin 3-segment robotic arms that can reach towards the firing position from below the actual arms and move the weapon back and forth.
The small-slot pair is smaller and shorter than the medium-slot pair above.
Large-slot is one short sturdy 2-segment arm that only tilts the large weapon back / partly out of view from front or brings it forward into fireing position
Note: for large armors, the utility arm's base moves to the right (mirroring the heavy slot, but still using the correct dimensions)
(it might be the case that the utility arm lengths/dimensions are still a bit over-proportioned since they were designed for the capsule => scaling them down is fine as part of the plan for visual clarity.)
```
Concept sources: `csvs/unbound - armors - public summary.csv` rows "main arm: has approximately the same size as a normal arm. hand actuator interchangable (arm-slot) but by default a multifunctional 'hand' that can toss grendes/grab the flag.", "arm array: in pairs of two, orthogonal to spine. from bottom to top growing in size. the upper pairs work as weapon slots. when weapon is inactive they hold it on the armors back, reload with help of the smaller arms, when active the gun is held such that the human arms can aim it and pull the trigger.", "melee weapon: is attached to left arm such that it can be drawn at any time", "side arm: is attached to right arm with some mechanic that can snap it into the right hand at any time", "targeting laser: … (they are stabilized by the utility arms anyhow)".
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Every carried weapon hangs on something physical. Small and medium weapons ride pairs of thin robotic arms that grow from the backpack's sides and carry them between the back and the firing position. A heavy's large weapon rides one short, sturdy arm that tips it back over the left shoulder. The sidearm is strapped to the right forearm and the sword to the left forearm (CSV). The utility arm shrinks to about the size of a human arm (CSV "main arm"); the heavy's utility arm moves to the right to make room for the large arm. Its throw release point moves in to what that arm can reach (developer, 2026-09-28).

## Scope

In:
1. Carrier-arm geometry per suit in `//unbound/modelling:suit`:
   - a small pair and a medium pair (3 segments each, mirrored left/right members) on the backpack's sides, medium above small;
   - a large arm (2 segments) on the backpack's top left;
   - each present only if the suit's capacity has that class.
2. Rest positions per carrier (replacing `IdleMount`/`IdlePositions`):
   - sidearm carrier: along the outside of the posed right forearm; melee: along the outside of the posed left forearm (developer, 2026-09-28);
   - small: upright behind the backpack on the right; medium: upright behind the backpack on the left;
   - large: lying back above the left shoulder, muzzle pointing backward 20° above horizontal.
3. `carrierArmPoses`: every carrier arm reaches its weapon's attach points on the drawn box every frame (rest, switch blend, firing), stays attached while firing (CSV "stabilized by the utility arms"), and folds when its carrier is empty.
4. Utility arm, all derived from the body:
   - segments of one third of the human arm, raised only as far as the throw point needs;
   - radius 4/5 of the human arm's;
   - root at the backpack's top centre, or right of centre on a suit with a large carrier (mirror of the large-arm root);
   - `k_throw` release point derived and moved in (sim change: grenades, mines, protectors and flag throws spawn there);
   - keyframes scale against a fixed 300 mm reference segment.
5. 3D drawing of the carrier arms for every agent in every view, including first person, and in both suit models.
6. Four checked-in scene scripts.

Out (non-goals and follow-ups):
- 2D slice drawing of carrier arms: follow-up. The 2D view keeps drawing boxes and the utility arm.
- Transition animation beyond the arms following the blended box: follow-up (backlog line 4).
- The CSV's smaller arms below the weapon pairs, and reloading with them: follow-up.
- Collision between carrier arms, the utility arm and rest boxes of other carriers beyond the tested pairs: art critic and playtest judge.
- A small weapon in the arm slot: follow-up (see PLAN-held-weapon-poses).
- The throwing arm's return trajectory (NEXT--3 backlog, ISSUES "Modelling-firing-positions leftovers" (f)): unchanged here.

## Current state

- After PLAN-held-weapon-poses:
  - `carrierClass(suit, weapons, slot)` (`//unbound/game:loadout`);
  - `solveTwoBone` (`pose:arm_chain`);
  - `humanArmPoses`, `rightGripPoint`, `meleeHandPoint` (`pose:human_arm`);
  - `posedBodyPartPoses` (`pose:body`);
  - `firingMountForSlot` keyed on carrier;
  - the shoulder pivot.
- `unbound/modelling/suit/suit_geometry.hpp`:
  - `ArmGeometry{root, segment_length, segment_radius}`: root `derivedArmRoot` = backpack top centre; lengths 300/500/700 mm and radii 40/67/93 mm are literals in `SuitGeometryInputs`.
  - `IdleMount`, `IdlePosition(s)`, `derivedIdlePositions` (hips, a four-wide back stack, left-shoulder stow), `idleMount(category)`.
  - `firing[k_throw]` literals (600, −200, 250) / (1000, −333, 417) / (1400, −467, 583) mm; static_asserts in `detail::suitGeometryRowHolds`.
- `src/unbound/pose/weapon_motion.hpp`: `idleWeaponPose(state, aim_dir, slot)` reads the idle mounts; `weaponBoxPoses` blends idle↔held.
- `src/unbound/pose/arm_pose.hpp`:
  - `utilityArmSpec`, `armKeyframes` (Light-suit mm), `armKeyframeScale = segment_length(suit) / segment_length(light)`, `armPose`, `armWeaponBoxPose`;
  - the body clearance test (`arm_pose_test.cc`, tolerance `k_arm_body_clip_tolerance_mm = 0`, against static `suitBody`) and flag framing (`flag_pose_test.cc`; heavy margin 0.031 against a 0.03 floor, ISSUES "Suit-body-model leftovers" (d)).
- `src/unbound/physics/weapon_pose.hpp` `throwOrigin` = `firingPoint(k_throw)`, eye-rigid, documented "at least `radius + 70 mm` from the axis for every aim". Read by `action_gate.cpp`, `projectile.cpp` (throw and flag launch bases) and `arm_pose.hpp`.
- `render/entity_effects.cpp` `addArm` draws the utility arm (spheres + trimmed cylinders, `k_arm_darken_scale`).
- ISSUES this plan closes or narrows:
  - "Modelling-firing-positions leftovers" (b) (idle sidearm and melee in the shoulder-thruster flames): closed, they move to the forearms.
  - "Suit-body-model leftovers" (e) (idle utility arm "A" silhouette, back-stack weapons towering above the helmet): narrowed.
  - "Models v3 leftovers" (a) (heavy joint beads): the utility arm's radius now scales with the body.

## Design

### Carrier arms (`//unbound/modelling:suit`)

Let `p` be the suit's proportions and `L = bodyLandmarks(p)`.

```cpp
struct CarrierArmGeometry { FrameOffsetMm root; U8 segment_count; MilliMeterI32 segment_length; MilliMeterI32 segment_radius; };
struct CarrierArms { CarrierArmGeometry small_pair; CarrierArmGeometry medium_pair; CarrierArmGeometry large_arm; };
```

- A pair's `root` is its right member's root; the left member's is `mirroredAcrossRight(root)`. The large arm is a single arm and its `root` is itself.
- `segment_count == 0` marks an absent carrier: `capacity.small`, `capacity.medium` or `capacity.large` is 0 (light: no medium pair and no large arm; medium: no large arm).
- Roots (derived, `derivedCarrierRoots(p)`):
  - small pair `(backpack_half.right, L.backpack_forward, L.backpack_bottom + backpack_half.up·2/3)`;
  - medium pair `(backpack_half.right, L.backpack_forward, L.backpack_bottom + backpack_half.up·4/3)`;
  - large arm `(−backpack_half.right/2, L.backpack_forward, L.backpack_top)`.
  Small below medium below the utility arm at the top: the CSV's "from bottom to top growing in size".
- Segment counts, lengths and radii (new `SuitGeometryInputs::carrier_segment_lengths {small, medium, large}` literals; radii derived):

  | suit | small pair | medium pair | large arm |
  |---|---|---|---|
  | light | 3 × 230, r = arm_radius/3 | — | — |
  | medium | 3 × 290, r = arm_radius/3 | 3 × 320, r = arm_radius·2/5 | — |
  | heavy | 3 × 350, r = arm_radius/3 | 3 × 380, r = arm_radius·2/5 | 2 × 300, r = arm_radius |

  - Source: planner estimate, 2026-09-28. The farthest attach point at the firing position (a medium impaler's side face; the chaingun L's rear-bottom edge at −45°) sits within 90 % of the chain's length, plus 10 % slack.
  - Radii: backlog "thin" for the pairs, "sturdy" for the large arm.
  - Rule for the coder: if the reach criterion below fails for a suit and carrier, raise that segment length in 10 mm steps to the smallest passing value, keeping small < medium per suit, and record the new value in the table's source comment.
- Static asserts:
  - presence matches capacity;
  - small root `up` < medium root `up` < `arm.root.up`;
  - small segment length < medium, and small radius < medium radius, per suit;
  - the large arm has 2 segments, the pairs 3;
  - every radius > 0 and < its segment length.

### Rest positions (`//unbound/modelling:suit` data, `pose:weapon` pose)

Data, derived (`derivedCarrierRests(p)`), body frame:
- `k_max_small_rest_half_width` / `k_max_medium_rest_half_width`: the largest `weaponBoxHalfExtents(w).right` over weapons whose category ranks ≤ small / ≤ medium (constexpr over the weapon table; today impaler S 193, impaler M 234 mm). This needs a new target edge `modelling:suit → modelling:weapon`, inside the modelling package.
- `small_rest_anchor = (k_max_small_rest_half_width + 20, L.backpack_forward − backpack_half.forward − 20, L.backpack_bottom)`.
- `medium_rest_anchor = (−(k_max_medium_rest_half_width + 20), same forward, same up)`.
- `large_rest_anchor = (−(shoulder_half_width + 20), shoulder_joint_radius, shoulder_up + shoulder_joint_radius + 20)`.
- `k_large_rest_elevation = 20 deg`.

Poses (`idleWeaponPose`, new signature), with heading `h = headingBasis(aim.frame)`, `x, y, z` = the weapon's half extents, `P(o) = detail::bodyPoint(state, h, o)`:
- small or medium carrier:
  - `forward = world up`, `right = h.right`, `up = cross(forward, right)` (= `h.horizontal`, facing the body, today's back-stack convention);
  - `center = P(anchor) − h.horizontal·y + world_up·z`: rear face on the anchor's height, body-facing face on the plane 20 mm behind the backpack.
  - By construction the small and medium rests never overlap: they sit on opposite sides of the mirror plane, each at least 20 mm from it.
- large carrier:
  - `forward = −h.horizontal·cos20° + world_up·sin20°` (muzzle back), `right = −h.right`, `up = cross(right, forward)`;
  - `center = P(anchor) + forward·z + up·y` (the rear-bottom edge centre on the anchor, above the left shoulder joint and just ahead of it);
  - `shoulder_half_width + 20` keeps even the chaingun L (half width 325) 5 mm clear of the heavy's head sphere.
- sidearm carrier, on the right forearm of `humanArmPoses(state, aim, now).right` (elbow `E`, wrist `W`):
  - `forward = unit(W − E)`;
  - `n` = `h.right` minus its `forward` component, normalised (if shorter than 1e-6: `world_up`), and `right = n`, `up = cross(right, forward)`;
  - `center = (E + W)/2 + n·(arm_radius·9/10 + x + 5 mm)`.
- melee carrier: the same on the left forearm with `n` from `−h.right` and `right = −n`, so the blade's flat faces outward.
- An arm-slot weapon still rests in the utility arm (`armWeaponBoxPose`, unchanged).

The heavy's medium rest reaches `backpack_bottom + 2·260 = 1850 mm` at most, and the large rest's lowest point is at or above `shoulder_up + shoulder_joint_radius + 20 = 1940 mm`, so the two never overlap.

### Carrier-arm poses (`//src/unbound/pose:carrier_arm`, new, `pose/carrier_arm_pose.hpp`)

For each present carrier arm, with `B` the drawn box of the slot `s` whose `carrierClass(...) == ` that class (`weaponBoxPoses(state, aim, now)[s]`):
- Attach points:
  - pair, right member: `B.center + B.right·x`; left member: `B.center − B.right·x`;
  - large arm: `B.center − B.forward·z − B.up·y` (rear-bottom edge centre).
- Pair members: `solvePosture(spec, root, target, hint)` with `spec = {segment_length ×3, bend_max 160°, root cone 170° about (0, 0, −1), rest_direction (0, 0, −1), max_rate 40}` and `hint` the straight-down chain from the root. Deterministic and stateless, so a joined client draws the same.
- Large arm: `solveTwoBone(root, target, len, len, world_up − h.right)` (elbow up and out).
- Empty carrier (present, no slot assigned, or its slot holds `k_none`): fold target `P(root) + h.horizontal·(−segment_length) + world_up·(−segment_length)` for a pair member, `P(root) + h.horizontal·(−segment_length)` for the large arm.
- The carriers stay attached while their weapon is at the firing position, following the box through the switch blend both ways.

### Utility arm (`//unbound/modelling:suit`, `pose:pose`)

- `derivedArmRoot(p, capacity)`: `right = capacity.large > 0 ? backpack_half.right/2 : 0`; forward and up as today. Heavy: `(120, L.backpack_forward, L.backpack_top)`, the mirror of the large-arm root.
- `derivedThrowOffset(p, eye_height, radius)` (aim frame from the eye; `firing[k_throw]`): `(radius + 100, L.backpack_forward, L.backpack_top + 200 − eye_height)` = light `(400, −170, 70)`, medium `(600, −260, 20)`, heavy `(800, −360, −20)`.
  - Source: developer decision 2026-09-28 (move the throw point in); planner rule: beside the backpack's top, 200 mm above it, 100 mm outside the capsule so a grenade clears the hit capsule (the existing `radius + 70` guarantee holds).
  - `throwOrigin` stays eye-rigid.
- `derivedArmSegmentLength`: the larger of
  - the smallest multiple of 10 mm ≥ `(upper_arm_length + forearm_length)/3`, and
  - the smallest multiple of 10 mm `s` with `(27·s)² ≥ 100·|T − root|²`, where `T` is the level-aim throw point in the body frame `(o.right, o.forward, eye_height + o.up)` (reachable at 90 % extension).
  Values: light 190, medium 240, heavy 270 mm (was 300/500/700). Integer arithmetic.
- `segment_radius = arm_radius·4/5` (40/60/84 mm; was 40/67/93).
- `SuitGeometryInputs` loses `arm_segment_length` and `arm_segment_radius`. Its `firing[k_throw]` entry must be `{}` (static_assert) and `makeSuitGeometry` writes the derived row.
- `armKeyframeScale(suit) = segment_length(suit) / k_arm_keyframe_reference_segment` with `k_arm_keyframe_reference_segment = 300 mm`, the light segment the Light-mm keyframes were authored for. Before this plan the divisor was the light suit's own segment length (300 mm too), so every keyframe keeps its meaning.
- Rule for the coder: if the utility-arm body clearance test (`arm_pose_test.cc`, tolerance 0) or the flag framing test (`flag_pose_test.cc`) fails after the change, retune only the idle keyframe offsets (`armKeyframes`, Light mm) of the failing item in 10 mm steps, choosing the smallest change that passes, and record the value in its Doxygen. Do not loosen either test.
- Kernel identity: throws and flag throws move, so `k_kernel_identity_hash` changes. Edit it in that commit and name it there.

### Rendering (`render:entity_effects`, `renderer3d_impl.cpp`)

`render::addCarrierArms(entity_renderer, state, aim, now, body_color)` draws every arm of `carrierArmPoses` as `addArm` draws the utility arm:
- a sphere at each joint (radius `segment_radius·k_arm_elbow_joint_radius_scale`) and trimmed cylinders between;
- no hand sphere (the effector sits on the weapon);
- colour `scaledRgb(body_color, k_arm_darken_scale)`.

Call it wherever `addArm` is called: remote agents, and the ego in every view mode including first person, in both suit models. This matches the developer's 2026-09-28 decision that first person shows the carriers.

### Modules and dependencies

- `//unbound/modelling:suit` → `//unbound/modelling:weapon` (new target edge inside modelling; modelling still reaches only `//unbound/common`, assertion 8).
- New `//src/unbound/pose:carrier_arm`: deps `:arm_chain`, `:body_frame`, `:weapon`, `//src/unbound/core`, `//src/unbound/physics:types`, `//unbound/game:loadout`, `//unbound/modelling:suit`.
- `render:entity_effects` → `pose:carrier_arm`.
- `pose:weapon` already depends on `:human_arm` (PLAN-held-weapon-poses).
- No package edge is new. Render thread only, except the throw offset (sim, via `throwOrigin`). No wire, config or binding change.

### Numbers and sources

| Number | Value | Source / where |
|---|---|---|
| carrier roots | derived from proportions | engineering choice, CSV "from bottom to top growing" |
| carrier segment lengths | table above | planner estimate 2026-09-28 + reach rule |
| carrier radii | arm_radius ×1/3, ×2/5, ×1 | backlog "thin" / "sturdy" |
| rest gaps | 20 mm, sidearm/melee 5 mm | engineering choice |
| large rest elevation | 20° | the old stow tilt, kept |
| utility segment | max(human arm/3, throw reach at 90 %) | CSV "main arm … same size as a normal arm", developer 2026-09-28 |
| utility radius | arm_radius·4/5 | CSV "main arm", engineering choice |
| throw offset | derived | developer 2026-09-28; clears the capsule by 100 mm |
| keyframe reference | 300 mm | the light segment the keyframes were authored for |

### Public API sketch

`unbound/modelling/suit/suit_geometry.hpp`:
```cpp
/// \brief One carrier arm in the body frame: `root` (for a pair: the right member's; the left
///   member's is `mirroredAcrossRight(root)`), `segment_count` segments of `segment_length` drawn
///   with `segment_radius`. `segment_count == 0`: the suit has no such carrier.
struct CarrierArmGeometry {
    FrameOffsetMm root;
    U8 segment_count;
    MilliMeterI32 segment_length;
    MilliMeterI32 segment_radius;
};

/// \brief A suit's carrier arms: the small and medium pairs (3 segments) and the large arm
///   (2 segments). Present iff the suit's `capacity.small`/`medium`/`large` is non-zero.
struct CarrierArms {
    CarrierArmGeometry small_pair;
    CarrierArmGeometry medium_pair;
    CarrierArmGeometry large_arm;
};

/// \brief Where each carrier rests its weapon, in the body frame: `small`/`medium` the centre of
///   the rest box's rear face edge nearest the body (the box stands upright behind the
///   backpack), `large` the rear-bottom edge centre of the box lying back over the left shoulder.
struct CarrierRests {
    FrameOffsetMm small;
    FrameOffsetMm medium;
    FrameOffsetMm large;
};

/// \brief The large carrier's rest elevation: its muzzle points backward this far above the
///   horizontal.
inline constexpr DegreeI32 k_large_rest_elevation = 20 * deg;

/// \brief The largest `weaponBoxHalfExtents(w).right` over every weapon whose category ranks at
///   most `category` (side arm, small or medium) in the `slotMeetsCapacity` ranking.
/// \pre `category` is `k_side_arm`, `k_small` or `k_medium`.
[[nodiscard]] constexpr MilliMeterI32 maxRestHalfWidth(weapon::WeaponCategoryType category);

/// \brief The carrier arms of proportions `p` for capacity `capacity`: roots as documented in
///   PLAN-weapon-carrier-arms "Carrier arms" (small pair below medium pair on the backpack's
///   sides, large arm on its top left), `segment_count` 3/3/2 or 0 when that capacity is 0,
///   radii `arm_radius/3`, `arm_radius*2/5`, `arm_radius`, lengths from `lengths` (small, medium,
///   large). Pure integer arithmetic.
[[nodiscard]] constexpr CarrierArms derivedCarrierArms(BodyProportions const& p,
                                                       suit::WeaponCapacity const& capacity,
                                                       std::array<MilliMeterI32, 3> const& lengths);

/// \brief The rest anchors of `p` (with `L = bodyLandmarks(p)`): `small = (maxRestHalfWidth(small)
///   + 20, L.backpack_forward - backpack_half.forward - 20, L.backpack_bottom)`, `medium` the same
///   with `right = -(maxRestHalfWidth(medium) + 20)`, `large = (-(shoulder_half_width + 20),
///   shoulder_joint_radius, shoulder_up + shoulder_joint_radius + 20)`.
[[nodiscard]] constexpr CarrierRests derivedCarrierRests(BodyProportions const& p);

/// \brief The utility-arm root of `p`: `(capacity.large > 0 ? backpack_half.right / 2 : 0,
///   bodyLandmarks(p).backpack_forward, bodyLandmarks(p).backpack_top)` -- right of centre,
///   mirroring the large arm's root, on a suit with a large carrier.
[[nodiscard]] constexpr FrameOffsetMm derivedArmRoot(BodyProportions const& p,
                                                     suit::WeaponCapacity const& capacity);

/// \brief The throw release point (aim frame from the eye) of `p`: `(radius + 100,
///   L.backpack_forward, L.backpack_top + 200 - eye_height)`, `L = bodyLandmarks(p)`.
[[nodiscard]] constexpr FrameOffsetMm derivedThrowOffset(BodyProportions const& p,
                                                         MilliMeterI32 eye_height,
                                                         MilliMeterI32 radius);

/// \brief The utility arm's segment length: the larger of the smallest multiple of 10 mm at least
///   `(upper_arm_length + forearm_length) / 3` and the smallest multiple of 10 mm `s` with `(27 s)^2
///   >= 100 |T - root|^2`, `T = (throw.right, throw.forward, eye_height + throw.up)` (the level-aim
///   throw point in the body frame): the release point lies within 90 % of the three segments.
[[nodiscard]] constexpr MilliMeterI32 derivedArmSegmentLength(BodyProportions const& p,
                                                              FrameOffsetMm root,
                                                              FrameOffsetMm throw_offset,
                                                              MilliMeterI32 eye_height);
```
`SuitGeometry` gains `CarrierArms carriers;` and `CarrierRests rests;`. It loses `IdlePositions idle`; `IdleMount`, `IdlePosition(s)`, `k_back_stack_positions`, `derivedIdlePositions` and `idleMount` are deleted. `k_suit_geometries`' `\detail` replaces the idle clauses with the carrier and rest invariants and the new sources; the arm clauses gain "root right as `derivedArmRoot`".

`src/unbound/pose/weapon_motion.hpp`:
```cpp
/// \brief The resting box of the weapon in `slot`, by the carrier that holds it (`c =
///   carrierClass(state.suit_type, state.loadout.weapons, slot)`): `k_side_arm` along the outside
///   of the right forearm of `humanArmPoses(state, aim, now)`, `k_melee` along the outside of the
///   left forearm, `k_small`/`k_medium` upright behind the backpack on the right/left, `k_large`
///   lying back over the left shoulder, muzzle backward.
/// \pre `aim.frame` unit; `slot` is `k_melee` or `k_weapon_1..4` and occupied.
/// \detail With `h = detail::headingBasis(aim.frame)`, `(x, y, z)` the weapon's half extents and
///   `P` = `detail::bodyPoint(state, h, .)`: small/medium: `forward` world up, `right = h.right`,
///   `up = cross(forward, right)`, `center = P(rest) - h.horizontal*y + world_up*z` (`rest =
///   suitGeometry(suit).rests.small/.medium`). Large: `forward = -h.horizontal*cos(e) +
///   world_up*sin(e)` (`e = k_large_rest_elevation`), `right = -h.right`, `up = cross(right,
///   forward)`, `center = P(rests.large) + forward*z + up*y`. Forearm (sidearm: right arm, `s =
///   +1`; melee: left arm, `s = -1`) with elbow `E`, wrist `W`: `forward = unit(W - E)`, `n` =
///   `s*h.right` minus its `forward` component, normalised (world up if shorter than 1e-6),
///   `right = s*n`, `up = cross(right, forward)`, `center = (E + W)/2 + n*(arm_radius*9/10 + x + 5
///   mm)`. The small, medium and large rests depend on `aim.frame` only through its heading.
[[nodiscard]] inline WeaponBoxPose idleWeaponPose(PlayerState const& state, WeaponAim const& aim,
                                                  TickPoint now, InventorySlot slot);
```
`weaponBoxPoses`' `\detail` reads `idleWeaponPose(state, aim, now, slot)`; its blending is unchanged.

`src/unbound/pose/carrier_arm_pose.hpp` (new):
```cpp
/// \brief One posed carrier arm: `joint[0]` the root .. `joint[segment_count]` the effector,
///   world space; which carrier (`k_small`, `k_medium`, `k_large`) and side (`k_left`/`k_right`
///   member of a pair, `k_left` for the large arm); drawn `segment_radius`.
struct CarrierArmPose {
    weapon::WeaponCategoryType carrier = weapon::WeaponCategoryType::k_none;
    BodySide side = BodySide::k_center;
    std::array<Vec3<Length>, 4> joint{};
    std::uint8_t segment_count = 0;
    Length segment_radius{};
};

/// \brief Every present carrier arm of a suit (at most 5: small pair, medium pair, large arm).
struct CarrierArmPoses {
    std::array<CarrierArmPose, 5> arms{};
    std::size_t count = 0;
};

/// \brief The carrier arms of `state` for `aim` at `now`, in the order small left, small right,
///   medium left, medium right, large; absent carriers skipped.
/// \pre `aim.frame` unit; `state.suit_type` valid; `state.slots.current`, `state.slots.previous`
///   < `k_inventory_slot_count`.
/// \detail `joint[0]` is `detail::bodyPoint(state, detail::headingBasis(aim.frame), root)` with
///   `root` the carrier's (mirrored for a left member). Consecutive joints are exactly
///   `segment_length` apart (relative 1e-6). Target: if a numbered slot `s` has `carrierClass(...)
///   == carrier` and `B = weaponBoxPoses(state, aim, now)[s]` is set, with `(x, y, z) =
///   B.half_extents`: right member `B.center + B.right*x`, left member `B.center - B.right*x`,
///   large arm `B.center - B.forward*z - B.up*y`; otherwise the fold target (pair member: root
///   `- h.horizontal*L - world_up*L`; large arm: root `- h.horizontal*L`, `L = segment_length`).
///   Pair members: `solvePosture` with lengths `L`, bends <= 160 deg, a 170 deg root cone about
///   world down, seeded by the straight-down chain; the effector is within
///   `k_arm_chain_target_tolerance_mm` of a target inside reach and limits. Large arm:
///   `solveTwoBone(root, target, L, L, world_up - h.right)`. Pure, deterministic, stateless.
[[nodiscard]] CarrierArmPoses carrierArmPoses(PlayerState const& state, WeaponAim const& aim,
                                              TickPoint now);
```

`src/unbound/pose/arm_pose.hpp`:
```cpp
/// \brief The segment length the Light-suit keyframes of `armKeyframes` were authored for.
inline constexpr MilliMeterF64 k_arm_keyframe_reference_segment = 300.0 * mm;

/// \brief `suitGeometry(suit).arm.segment_length / k_arm_keyframe_reference_segment`: every
///   Light-mm keyframe offset is multiplied by it, so the picture keeps its shape at every size.
[[nodiscard]] constexpr double armKeyframeScale(suit::SuitType suit);
```

`src/unbound/render/entity_effects.hpp`:
```cpp
/// \brief Every arm of `carrierArmPoses(state, aim, now)`: a sphere per joint
///   (`segment_radius * k_arm_elbow_joint_radius_scale`) and a cylinder per segment, trimmed at
///   the spheres, in `body_color` darkened by `k_arm_darken_scale`; no hand sphere.
void addCarrierArms(render3d::EntityRenderer& entity_renderer, PlayerState const& state,
                    WeaponAim const& aim, TickPoint now, SDL_FColor body_color);
```

## Acceptance criteria

1. `CarrierArms` and `CarrierRests` are in `k_suit_geometries` for every suit.
   - Presence follows capacity: light = small pair only; medium = small and medium pairs; heavy = all three.
   - The static_asserts listed in "Carrier arms" hold. `IdleMount`, `IdlePositions` and `idleMount` are gone.
2. Reach, for every suit × present carrier × weapon whose category ranks ≤ that class, the attach points lie within 9/10 of the chain length (`segment_count·segment_length`) of the root:
   - at the rest pose;
   - at the firing pose for view pitches −45…+45° in 5° steps, with the weapon placed through a loadout where `carrierClass` assigns it to that carrier.
   Then every effector is on its target within `k_arm_chain_target_tolerance_mm` (pairs) or 0.01 mm (large arm).
3. Rest boxes, for every suit and every loadout that passes `validateLoadout` with any weapon in the melee slot:
   - no two rest boxes of different slots overlap (envelopes as oriented boxes);
   - no small, medium or large rest box has a sample point strictly inside a part of `bodyPartPoses` (the static body);
   - a sidearm or melee rest box has no point strictly inside the other parts of `posedBodyPartPoses`, excluding its own forearm, elbow and hand.
4. The sidearm rest is parallel to the posed right forearm and outside it; melee likewise on the left. Both follow the forearm when it moves (switching to a two-handed weapon moves the strapped sidearm).
5. The small rest is right of the mirror plane and the medium rest left of it, both behind the backpack. The large rest's muzzle points backward (`forward` has a negative heading component) and its box lies above the left shoulder joint.
6. Utility arm:
   - root right offset `backpack_half.right/2` on the heavy and 0 on light and medium;
   - segment length equals the documented derivation (strictly shorter than before for medium and heavy, not longer for light);
   - radius `arm_radius·4/5`.
   `throwOrigin` is at least `radius + 70 mm` from the capsule axis for every aim, and the level-aim throw point lies within 9/10 of the utility arm's length from its root. `armPose` still passes its body clearance (tolerance 0) and flag framing tests, un-loosened.
7. A thrown grenade and a thrown flag spawn at the new `throwOrigin` (existing launch-basis relations). `k_kernel_identity_hash` is updated in that commit, and the commit message names the change.
8. The 3D renderer draws the carrier arms for every agent in first person, third person and side view, in both suit models.
9. `bazel test //...` green; `scripts/dependency-graph.sh --check` passes; the four scene scripts exist and run.

## Test contract

Never pin: segment lengths, root coordinates, rest anchor coordinates or throw offsets as literals. Test the relations and derivations named in the Doxygen, recomputed from `suitGeometry(...).body_proportions`, `suit::describe(...)` and `weaponBoxHalfExtents`.

- `maxRestHalfWidth`: equals the max over the weapon table filtered by category rank, for each of the three categories; non-decreasing side arm → small → medium.
- `derivedCarrierArms`:
  - presence by capacity (construct capacities with each class 0 or 1);
  - root order by `up`;
  - the pair's right-member root has `right > 0`;
  - segment counts;
  - radius relations.
- `derivedCarrierRests`, `derivedArmRoot`, `derivedThrowOffset`, `derivedArmSegmentLength`: recompute from the documented formulas on each suit's proportions. For the segment length, also assert both lower bounds hold and that `s − 10` fails one of them.
- `idleWeaponPose`:
  - Classes: each carrier class; two headings (yaw 0 and 90°); pitch −45, 0, +45 (the back rests are pitch-invariant; the forearm rests follow the posed arm).
  - Assert: orthonormal basis; the documented axis relations; the small/medium body-facing face on the plane 20 mm behind the backpack; left/right side; large forward's heading component < 0 and its lowest corner above the left shoulder joint's top; forearm rests at the documented distance from the forearm axis.
- `carrierArmPoses`:
  - Classes: suit × (carrier holding a weapon / empty); holding weapon at rest / mid-switch / firing; pitch −45, 0, +45.
  - Assert: count and order; roots; segment lengths; effector on target within tolerance when the target is within 9/10 reach; fold when empty (the effector at or toward the fold target, within reach).
  - Determinism: two calls give identical bits.
- Rest overlap and body clearance (criterion 3): enumerate legal loadouts per suit as in PLAN-held-weapon-poses' `carrierClass` test (all weapon combinations passing `validateLoadout`). Sample each envelope box's faces on a 9×9 grid and test strictly-inside against the other boxes and the body parts.
- Smoke, through `stepWorld`: a medium with its default loadout (`chaingun_s` in position 2, `disc_launcher_m` in position 3):
  - throw a grenade at level aim; the spawned grenade's position is `throwOrigin` rounded as `spawnFromBasis` documents;
  - switch to position 3 and wait out the switch; `carrierArmPoses`' medium members sit on the drawn box's side faces and the small members on the chaingun's rest box.
- Existing tests the coder updates, rewriting each as the new relation and never loosening it:
  - idle-mount clauses in `modelling/suit/suit_geometry_test.cc`;
  - `pose/weapon_motion_test.cc`'s idle pose cases;
  - utility-arm size and keyframe-scale cases in `pose/arm_pose_test.cc`;
  - throw-origin distance cases in `physics/weapon_pose_test.cc` and `physics/projectile_test.cc`.

## Playtest steps

Settings: `./play --host`, `graphics suit_model = body`, third person (`Z`), side view (`X`).

1. Heavy, default loadout, stand still, back view (turn the camera behind).
   - Correct: chaingun S upright behind the backpack on the right, disc launcher M upright on the left, both held by thin arm pairs from the pack's sides (small pair lower), the mortar lying back over the left shoulder on a short thick arm, the utility arm on the pack's top right, the shotgun strapped on the right forearm, the sword on the left forearm.
   - Wrong: weapons floating with no arm touching them, or boxes inside each other.
2. Same, press `2` (chaingun S) and watch the switch.
   - Correct: the small pair carries the gun from the back to the hands and stays attached under the arms while firing.
   - Wrong: the arms snap, detach, or pass through the torso.
3. Press `4` (mortar).
   - Correct: the short arm brings the mortar forward onto the left shoulder; the left human arm points along the aim.
4. Light, default loadout: throw a grenade (`F`, hold and release).
   - Correct: the utility arm is roughly as long as the suit's own arm and the grenade leaves beside the head, not from 60 cm to the right.
   - Compare the arcs with before: they spawn lower (by 18 cm for light, 40 cm for medium, 60 cm for heavy).
5. Heavy: carry the flag.
   - Correct: the flag is held by the utility arm on the right of the pack without clipping the large arm or the mortar.
6. First person, medium, `3` (disc launcher M).
   - Correct: the medium pair's forearms are visible reaching the gun from below the human arms.
   - Wrong: carrier segments crossing the screen centre.

## Scene scripts (coder adds, art critic judges)

- `carriers_a_heavy_back.sh`: `--suit heavy --weapons melee,shotgun,chaingun_s,disc_launcher_m,mortar,none --camera back --size 1280x720 --at 200`
- `carriers_b_switch_small.sh`: `--suit heavy --weapons melee,shotgun,chaingun_s,disc_launcher_m,mortar,none --camera side --size 1280x720 --do "switch:2@0,fire_hold:500@200" --at 50,100,300`
- `carriers_c_large_forward.sh`: `--suit heavy --weapons melee,shotgun,chaingun_s,disc_launcher_m,mortar,none --camera front --size 1280x720 --do "switch:4@0" --at 50,300`
- `carriers_d_throw_light.sh`: `--suit light --weapons melee,pistol,disc_launcher_s,none,none,none --camera third --size 1280x720 --do "throw_hold:600@0" --at 300,640,700`

## Sequencing

Each step builds and tests green on its own.

1. `modelling`:
   - `maxRestHalfWidth`, `CarrierArms`, `CarrierRests`, `derivedCarrierArms`, `derivedCarrierRests`;
   - the new `SuitGeometry` fields (`carriers`, `rests`) and the `carrier_segment_lengths` inputs, with static_asserts;
   - BUILD `:suit → :weapon`.
   Additive; nothing reads the new fields yet.
2. Sim change, one commit:
   - `derivedArmRoot(p, capacity)`, `derivedThrowOffset`, `derivedArmSegmentLength`, radius `arm_radius·4/5`;
   - removal of the literal arm and throw inputs;
   - `k_arm_keyframe_reference_segment`, keyframe retune per the rule;
   - updated existing tests;
   - `k_kernel_identity_hash`, named in the commit message.
3. `pose:weapon`: `idleWeaponPose(state, aim, now, slot)` on carriers and `weaponBoxPoses` reading it; delete `IdleMount`, `IdlePosition(s)`, `derivedIdlePositions`, `idleMount`, `k_back_stack_positions`; update their tests and every caller (`rg idleWeaponPose`, `rg IdleMount`).
4. `pose:carrier_arm`: `carrier_arm_pose.hpp`, BUILD target, tests.
5. `render`: `addCarrierArms` plus the calls in `renderer3d_impl.cpp` next to each `addArm`.
6. Scene scripts; `scripts/dependency-graph.sh --check`.

Parallelism: after PLAN-held-weapon-poses only (same files). Disjoint from PLAN-server-commands. Not in parallel with PLAN-trajectory-preview (`suit_geometry.hpp`, `weapon_pose.hpp`, `entity_effects.hpp`).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle (`:carrier_arm` → `:weapon` → `:human_arm`; nothing points back).
- [x] Simulation invariants in GUIDELINES.md hold (the throw offset is constexpr data; `throwOrigin` stays a pure function of state and aim).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
