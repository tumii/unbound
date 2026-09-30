# PLAN-robot-grippers: three-digit hands on the utility and large arm, clamps on the carrier pairs

Status: ready (start only after PLAN-human-hands is merged; both edit `render/entity_effects.cpp` and `animation/weapon_parts.hpp`)
High pair: no
Backlog source: none. The developer decided on 2026-09-30 that the planning conversation is the draft. His words, quoted:
- "improve fidelity (esp. hands w/ fingers, arm with grippers) to prepare for more movements"
- Grippers, asked and answered 2026-09-30: "Utility 3 digits, carriers clamp": "Utility arm and the heavy's large arm: two fingers plus an opposing thumb, two segments each. Small and medium carrier pairs: a simple two-jaw clamp, since they are thin and there are up to four of them."
- `docs/backlog/fix-arms-part-deux.md` (landed, quoted for the intent it set): "held items shall be modelled like they appear later (so when throwing a grenade, it shall be "in hand" ...)".
Concept sources: `csvs/unbound - armors - public summary.csv` rows "main arm": "hand actuator interchangable (arm-slot) but by default a multifunctional 'hand' that can toss grendes/grab the flag"; "arm array": "when weapon is inactive they hold it on the armors back ... when active the gun is held such that the human arms can aim it and pull the trigger". `docs/art/deep-core-armor-design-language.md` section 1 "Main manipulator": "It has a multi-finger gripper, not a two-prong claw."
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask.

## Goal

Every robotic arm ends in something that can hold: the utility arm and the heavy's large arm in a hub with two fingers and an opposing thumb, the small and medium carrier pairs in a two-jaw clamp, and each opens or closes with what the arm is doing.
Today the utility arm ends in a ball and the carrier arms end in nothing, so guns, grenades and the flag hang off bare stick ends.
No arm pose changes: the point where an arm holds something stays exactly where it is.

## Scope

- In:
  - `unbound/modelling/suit/gripper.hpp`: gripper geometry in integer mm from an arm's segment radius; `utilityGripper`, `carrierGripper` in `suit_geometry.hpp`.
  - `CarrierArmPose::holding`.
  - `src/unbound/animation/gripper_pose.hpp` (`:gripper`): posed grippers for the utility arm and for every carrier arm, with the grip chosen from state.
  - Both renderers draw the grippers and end each arm's last segment at the gripper's hub.
  - `k_arm_hand_radius_scale` (a floating-point size in `animation/weapon_parts.hpp`) is deleted; the hub radius is integer data in `modelling`.
- Out (non-goals and follow-ups):
  - `armPose` and `carrierArmPoses` return the same joints as before (the only change is the new `holding` flag). No reach, clearance or schedule changes.
  - The grasp point is the arm's effector; held things (round, flag, deployable, weapon, stowed gun) keep their poses.
  - No finger fitted to the held object's shape; a digit may overlap what it holds.
  - No gripper on a suit's human arms (PLAN-human-hands).
  - No interchangeable "hand actuator" per arm item.

## Current state

- `animation/arm_pose.hpp` (`:pose`): `ArmPose {joint[4], segment_count, segment_radius}`, `armPose(state, aim, now, flags)` (three segments, or two for `ArmItem::k_weapon` and `k_grapple`), `heldThrowableCenter` (the round sits on `joint[3]` during windup and throw), `heldPlaceablePose` (the deployable hangs from the hand by its top-rear edge), `armMotion`.
- `animation/flag_pose.hpp` (`:pose`): `heldFlagPose` (the pole through the hand; it calls `armPose`, so `armPose` cannot call it).
- `animation/carrier_arm_pose.hpp` / `.cpp` (`:carrier_arm`): `CarrierArmPose {carrier, side, joint[6], segment_count, segment_radius}`, `carrierArmPoses`: a pair member is on a target (the gun's front or aft end) or folded; the large arm is on its weapon's rail or at the idle keyframe.
- `animation/weapon_motion.hpp` (`:weapon`): `weaponBoxPoses(state, aim, now)`, `armWeaponBoxPose`.
- `animation/weapon_parts.hpp`: `k_arm_hand_radius_scale = 1.2`, `k_arm_root_joint_radius_scale`, `k_arm_elbow_joint_radius_scale`.
- `unbound/modelling/suit/suit_geometry.hpp`: `ArmGeometry` (`segment_radius` 35 mm, segments 200 / 200 / 400), `CarrierArms` (pair radii `arm_radius / 4` and `arm_radius * 3 / 10`, the large arm 200 / 200 at 35 mm).
- Rendering: `render/entity_effects.cpp` `addArm` (segment cylinders, joint spheres, a hand sphere at the effector, undarkened while something hangs off it), `addCarrierArms` (no sphere at the effector); `render/renderer.cpp` the same in 2D.
- ISSUES.md "Weapon-presentation leftovers" (g) "the first arm segment's flat cylinder cap at the root" is unrelated and stays open.

## Design

### Geometry (modelling, integer)

A gripper frame has its origin at the hub centre, `forward` out of the arm along its last segment, and `up`, `right = cross(forward, up)`. A digit's knuckle is a `FrameOffsetMm` `(right, forward, up)` on the hub; a digit lies on the `+up` or the `-up` side and closes toward the axis.

With `r` the arm's `segment_radius`:

| Quantity | Hand gripper (utility arm, large arm) | Clamp (small and medium pair members) |
|---|---|---|
| `hub_radius` | `r * 6 / 5` | `r * 6 / 5` |
| digits, segments per digit | 3, 2 | 2, 1 |
| `segment_length` | `r * 3 / 2` | `r * 3` |
| `half_width` | `r * 2 / 5` | `r * 4 / 5` |
| `half_thickness` | `r * 3 / 10` | `r / 2` |
| knuckles | fingers `(-/+(half_width * 6 / 5), 0, hub_radius * 4 / 5)`, thumb `(0, 0, -(hub_radius * 4 / 5))` | `(0, 0, +/-(hub_radius * 4 / 5))` |
| `grasp_offset` | `hub_radius + segment_length / 2` | `hub_radius + segment_length * 3 / 4` |

For `r = 35`: hub 42, segments 52, grasp offset 68. The hub radius is today's hand ball (`35 * 1.2`).
`grasp_offset` is the distance from the hub centre forward to the grasp point. The grasp point is the arm's effector (`joint[segment_count]`), so the hub sits `grasp_offset` back along the last segment and that segment is drawn that much shorter.

### Grips (animation)

`GripperGrip`: `k_open` (digits splayed away from the axis), `k_cradle` (digits parallel to `forward`, a knuckle's distance from the axis: room for a round), `k_closed` (digits converging on the axis ahead of the hub).
Curl per segment toward the axis, in degrees (negative is away from it): hand gripper open -15, 0; cradle 0, 0; closed 12, 12. Clamp (one segment) open -20; cradle 0; closed 18. Cradle is structural (all zero). The closed angles are chosen so the digit tips meet on the axis (`sin x + sin 2x = 16 / 25` for the hand, `sin x = 8 / 25` for the clamp, from the geometry ratios), which leaves a gap of about 0.2 (clamp) to 0.4 (hand) segment radii around the grasp point for a pole or rail. Open and closed are engineering choices judged in pictures and not pinned by tests, within the ordering `open < cradle < closed` on the first segment.

Which grip:

| Arm | Condition | Grip | Hold axis |
|---|---|---|---|
| Utility | `arm.item` is `k_weapon` or `k_grapple` | closed | the arm weapon box's `forward` (its rail) |
| Utility | carries a flag (first flag of `flags` with `phase == k_carried`, `holder == agent_id`, and `arm.item == k_flag`) | closed | the pole direction of `heldFlagPose` |
| Utility | `heldPlaceablePose` engaged | closed | that pose's `right` (the edge it hangs by) |
| Utility | `heldThrowableCenter` engaged | cradle | none |
| Utility | `armMotion` phase `k_return` | open | none |
| Utility | otherwise | cradle | none |
| Pair member | `holding` | closed | the held gun box's `right` |
| Pair member | not holding (folded) | open | none |
| Large arm | `holding` | closed | the held gun box's `forward` (its rail) |
| Large arm | not holding | cradle | none |

The first matching row wins.

Gripper axes: `forward = unit(joint[n] - joint[n - 1])` for the arm's `n = segment_count`. With a hold axis `h`: `right` = `h` made orthogonal to `forward` and normalised, `up = cross(right, forward)`, so the digits close across the held bar. Without one, or when that `right` is shorter than 1e-6 (the arm lies along the bar): `up` = world up made orthogonal to `forward` and normalised, or `heading.right` made orthogonal and normalised when that is shorter than 1e-6; `right = cross(forward, up)`.

`CarrierArmPose::holding`: true for a pair member that has a target in `carrierArmPoses`' rules (on the gun's front or aft end), false when folded; true for the large arm exactly when its carrier's slot is occupied.

### Rendering

- `addArm`: every segment as before except the last, whose cylinder ends at the hub centre; the hub as a sphere of `hub_radius`; each digit box through `addOrientedBox`. Hub and digits take the colour the hand ball took (undarkened while something hangs off the hand, else darkened).
- `addCarrierArms`: the same for every carrier arm, in the darkened body colour.
- 2D: the hub as the filled circle the hand ball was, digit boxes through the weapon-box rectangle routine.
- Cost per suit: light 1 hand gripper and 2 clamps (10 boxes, 3 hubs); medium 1 and 4 (14 boxes, 5 hubs); heavy 2 and 4 (20 boxes, 6 hubs).

### Files and dependency direction

- New `unbound/modelling/suit/gripper.hpp` in `//unbound/modelling:suit` (includes `frame_offset.hpp`, common units only). `suit_geometry.hpp` includes it and gains `utilityGripper`, `carrierGripper` and their `static_assert`s.
- `carrier_arm_pose.hpp` / `.cpp`: the `holding` field.
- New `src/unbound/animation/gripper_pose.hpp`, target `:gripper` (header-only; deps `:pose`, `:carrier_arm`, `:weapon`, `:body_frame`, `//src/unbound/core`, `//src/unbound/physics:types`, `//unbound/game:arm_item`, `//unbound/game:flag`, `//unbound/modelling:suit`). Nothing in `animation` includes it.
- `render:entity_effects`, `render:backend_2d`, `render:backend_3d` gain the dep `//src/unbound/animation:gripper` (package edges `render:* -> animation` exist).
- `animation/weapon_parts.hpp` loses `k_arm_hand_radius_scale`.

No thread, config, binding, wire or map change. The simulation reads none of this.

### Numbers

The ratios in the geometry table and the curl angles are engineering choices, first values for pictures; the ratios live in `handGripper` / `clampGripper`, the angles in `gripperCurl`. The hub ratio `6 / 5` is the former `k_arm_hand_radius_scale` (developer, 2026-09-15).

### Public API sketch

```cpp
// unbound/modelling/suit/gripper.hpp

/// \brief What a robotic arm ends in: `k_hand` a hub with two fingers and an opposing thumb, two
///   segments each; `k_clamp` a hub with two opposing jaws of one segment.
enum class GripperKind : U8 { k_hand, k_clamp };

/// \brief Most digits a gripper has.
inline constexpr std::size_t k_gripper_digit_max = 3;

/// \brief A gripper in its own frame (origin at the hub centre, `forward` out of the arm, `up`,
///   `right = cross(forward, up)`). The first `digit_count` entries of `knuckle` are the digits'
///   hinge centres on the hub; a digit with `knuckle.up > 0` closes toward `-up`, one with
///   `knuckle.up < 0` toward `+up`. Every digit has `segment_count` segments of `segment_length`,
///   `half_width` along `right`, `half_thickness` across. `grasp_offset` is the distance from the
///   hub centre forward to the point the gripper holds.
struct GripperGeometry {
    GripperKind kind;
    MilliMeterI32 hub_radius;
    MilliMeterI32 grasp_offset;
    U8 digit_count;
    U8 segment_count;
    std::array<FrameOffsetMm, k_gripper_digit_max> knuckle;
    MilliMeterI32 segment_length;
    MilliMeterI32 half_width;
    MilliMeterI32 half_thickness;
    constexpr bool operator==(GripperGeometry const&) const = default;
};

/// \brief The three-digit gripper of an arm drawn with `segment_radius` (`r`): `hub_radius = r *
///   6 / 5`; 3 digits of 2 segments; `segment_length = r * 3 / 2`; `half_width = r * 2 / 5`;
///   `half_thickness = r * 3 / 10`; knuckles `(-(half_width * 6 / 5), 0, hub_radius * 4 / 5)`,
///   `(half_width * 6 / 5, 0, hub_radius * 4 / 5)` (the fingers) and `(0, 0, -(hub_radius * 4 /
///   5))` (the thumb); `grasp_offset = hub_radius + segment_length / 2`. Integer arithmetic.
/// \pre `segment_radius > 0`.
[[nodiscard]] constexpr GripperGeometry handGripper(MilliMeterI32 segment_radius);

/// \brief The two-jaw clamp of an arm drawn with `segment_radius` (`r`): `hub_radius = r * 6 /
///   5`; 2 digits of 1 segment; `segment_length = r * 3`; `half_width = r * 4 / 5`;
///   `half_thickness = r / 2`; knuckles `(0, 0, hub_radius * 4 / 5)` and `(0, 0, -(hub_radius * 4
///   / 5))`, the third entry zero; `grasp_offset = hub_radius + segment_length * 3 / 4`. Integer
///   arithmetic.
/// \pre `segment_radius > 0`.
[[nodiscard]] constexpr GripperGeometry clampGripper(MilliMeterI32 segment_radius);

// unbound/modelling/suit/suit_geometry.hpp

/// \brief The utility arm's gripper: `handGripper(suitGeometry(t).arm.segment_radius)`.
/// \pre as `suitGeometry`.
/// \detail Per suit (static_asserted): `grasp_offset` is below every segment length of the arm (a
///   two-segment weapon arm ends on its second segment).
[[nodiscard]] constexpr GripperGeometry utilityGripper(suit::SuitType t);

/// \brief The gripper of `t`'s carrier of class `category`: `clampGripper(segment_radius)` of the
///   small or medium pair, `handGripper(segment_radius)` of the large arm.
/// \pre as `suitGeometry`; `category` is `k_small`, `k_medium` or `k_large` and that carrier is
///   present on `t` (`segment_count > 0`).
/// \detail Per suit and present carrier (static_asserted): `grasp_offset` is below the carrier's
///   `segment_length`.
[[nodiscard]] constexpr GripperGeometry carrierGripper(suit::SuitType t,
                                                       weapon::WeaponCategoryType category);
```

```cpp
// src/unbound/animation/carrier_arm_pose.hpp  (added field; every other field unchanged)

struct CarrierArmPose {
    ...
    /// True for a pair member that is on a target (the gun's front or aft end, by
    /// `carrierArmPoses`' rules) and false when it is folded; true for the large arm exactly when
    /// its carrier's slot is occupied.
    bool holding = false;
};
```

```cpp
// src/unbound/animation/gripper_pose.hpp

/// \brief How far a gripper is closed.
enum class GripperGrip : std::uint8_t { k_open, k_cradle, k_closed };

/// \brief Most boxes a posed gripper has (3 digits of 2 segments).
inline constexpr std::size_t k_gripper_part_max = 6;

/// \brief One posed gripper in world space: the hub sphere (`hub_center`, `hub_radius`) and the
///   first `count` entries of `parts`, digit by digit in `knuckle` order, within a digit root to
///   tip, each in the `WeaponBoxPose` convention (axes unit, orthogonal, `up == cross(right,
///   forward)`).
struct GripperPose {
    Vec3<Length> hub_center{};
    Length hub_radius{};
    std::array<WeaponBoxPose, k_gripper_part_max> parts{};
    std::size_t count = 0;
    GripperGrip grip = GripperGrip::k_open;
};

/// \brief The curl of each segment of a digit of a `kind` gripper in `grip`, radians, root to tip,
///   positive toward the gripper's axis and negative away from it; the second value is 0 for
///   `k_clamp`.
/// \detail `k_cradle`: all 0. `proximal` is negative for `k_open` and positive for `k_closed`;
///   `distal` is 0 or more for every grip; every magnitude is below pi/2.
struct GripperCurl {
    double proximal;
    double distal;
};
[[nodiscard]] constexpr GripperCurl gripperCurl(GripperKind kind, GripperGrip grip);

/// \brief `geometry` holding the point `grasp`, pointing along `forward` with `up`.
/// \pre `forward`, `up` unit and orthogonal.
/// \detail `right = cross(forward, up)`; `hub_center = grasp - forward * grasp_offset`;
///   `hub_radius` the geometry's; `count = digit_count * segment_count`. For digit `i` with knuckle
///   `k`, `K = hub_center + right * k.right + forward * k.forward + up * k.up`, `n = -up` when
///   `k.up > 0`, else `+up`, and `(x, y) = gripperCurl(kind, grip)`: `d1 = forward cos x + n sin
///   x`; first box centre `K + d1 * l/2`, `forward = d1`, `right = right`, `up = cross(right,
///   d1)`, half extents `(half_width, half_thickness, l/2)` with `l = segment_length`; for a
///   two-segment digit `d2 = forward cos(x + y) + n sin(x + y)` and the second box centre `K + d1
///   * l + d2 * l/2`, built likewise.
///   Consequences: in `k_cradle` every box has the gripper's axes (within 1e-12); the far end of a
///   digit's last box is closer to the line through `hub_center` along `forward` in `k_closed`
///   than in `k_cradle`, and closer in `k_cradle` than in `k_open`; the boxes and the hub move
///   rigidly with `grasp`, `forward`, `up`. Pure.
[[nodiscard]] inline GripperPose gripperPose(GripperGeometry const& geometry,
                                             Vec3<Length> const& grasp,
                                             Vec3<double> const& forward, Vec3<double> const& up,
                                             GripperGrip grip);

/// \brief The utility arm's gripper for `state`.
/// \pre as `armPose` (`aim.frame` unit).
/// \detail With `A = armPose(state, aim, now, flags)`, `n = A.segment_count`: `grasp =
///   A.joint[n]`, `forward = unit(A.joint[n] - A.joint[n - 1])`, geometry
///   `utilityGripper(state.suit_type)`. Grip and hold axis, first match:
///   `state.arm.item` is `k_weapon` or `k_grapple`: `k_closed`, axis `armWeaponBoxPose(state, aim,
///   now).forward`; the agent carries a flag of `flags` (`phase == k_carried`, `holder ==
///   state.agent_id`) and `state.arm.item == k_flag`: `k_closed`, axis the unit pole direction
///   (bottom to top) of `heldFlagPose(state, that flag, aim.frame, now)`;
///   `heldPlaceablePose(state, aim, now)` engaged: `k_closed`, axis its `right`;
///   `heldThrowableCenter(state, aim, now)` engaged: `k_cradle`, no axis; `armMotion(state).phase
///   == k_return`: `k_open`, no axis; otherwise `k_cradle`, no axis.
///   Axes: with an axis `h`, `right` = `h` made orthogonal to `forward` and normalised and `up =
///   cross(right, forward)`; with no axis, or when that `right` is shorter than 1e-6, `up` = world
///   up made orthogonal to `forward` and normalised (`detail::headingBasis(aim.frame).right` made
///   orthogonal and normalised when shorter than 1e-6).
///   The result is `gripperPose(geometry, grasp, forward, up, grip)`. So `hub_center` lies on the
///   arm's last segment, `grasp_offset` short of its end. Pure.
[[nodiscard]] inline GripperPose utilityGripperPose(PlayerState const& state, WeaponAim const& aim,
                                                    TickPoint now,
                                                    std::span<FlagState const> flags);

/// \brief The grippers of `carrierArmPoses(state, aim, now)`, same order and count.
struct CarrierGripperPoses {
    std::array<GripperPose, 5> grippers{};
    std::size_t count = 0;
};

/// \brief One gripper per carrier arm of `state`.
/// \pre as `carrierArmPoses`.
/// \detail For arm `i` of `carrierArmPoses(state, aim, now)` with `n = segment_count`: `grasp =
///   joint[n]`, `forward = unit(joint[n] - joint[n - 1])`, geometry `carrierGripper(suit,
///   arm.carrier)`. With `B` the `weaponBoxPoses(state, aim, now)` box of the carrier's slot (the
///   slot `carrierArmPoses` documents): a pair member that is `holding`: `k_closed`, axis
///   `B.right`; not holding: `k_open`, no axis; the large arm `holding`: `k_closed`, axis
///   `B.forward`; not holding: `k_cradle`, no axis. Axes and result as `utilityGripperPose`.
///   Pure.
[[nodiscard]] inline CarrierGripperPoses carrierGripperPoses(PlayerState const& state,
                                                             WeaponAim const& aim, TickPoint now);
```

## Acceptance criteria

Each holds for the light, the medium and the heavy suit.

1. `armPose` returns the same joints as before for every state; `carrierArmPoses` returns the same joints, sides, counts and radii, plus `holding`.
2. `utilityGripper(t)` and `carrierGripper(t, c)` for every present carrier satisfy their `static_assert`s; `unbound/modelling` gains no dependency and no floating point.
3. `k_arm_hand_radius_scale` no longer exists; no hand ball is drawn at a robotic arm's effector.
4. Every robotic arm of the suit draws a hub on its last segment and its digits: 3 digits on the utility arm and (heavy) the large arm, 2 jaws on each pair member.
5. The grip follows the table: closed on a carried flag, an arm weapon, a grapple launcher, a held deployable and a held gun; cradle around a round in the hand and at idle; open on a folded pair member and during the throw's return.
6. Held things are drawn where they were: the round, the flag pole, the deployable, the arm weapon and every stowed or handed gun have unchanged poses.
7. Nothing under `src/unbound/physics/` is modified; `replay_test` passes.
8. `bazel build //...`, `tools/run_tests.sh`, `scripts/dependency-graph.sh --check` pass; no edge line is added to `scripts/dependency_rules.txt`.
9. Pictures at 1280x720 and 1920x1080, back and side view per suit: idle with stowed guns; a grenade at full windup; a carried flag; a deployable held into view; one frame mid hand-over. In each the digits are on the far side of the hub from the arm, a held pole or rail passes between closed digits, and no last segment pokes through its hub.

## Test contract

Relations only; no ratio or angle as a literal.

- `handGripper`, `clampGripper` (`//unbound/modelling:gripper_test`): the documented formulas recomputed for several radii including each suit's; digit and segment counts; the fingers mirror each other across `right == 0` and the thumb lies on the opposite `up` side; the clamp's jaws are mirror images across `up == 0`; constant-expression use. `segment_radius <= 0` is undefined, not tested.
- `utilityGripper`, `carrierGripper`: equal the documented constructor call for every suit and present carrier; `grasp_offset` below the last segment's length. An absent carrier or another category is undefined, not tested.
- `gripperCurl`: cradle is zero; the sign of `proximal` per grip; `distal` not negative; every magnitude below pi/2; the clamp's second value is zero.
- `gripperPose`, for both kinds and all three grips, on an axis-aligned and on a rotated and translated frame: `hub_center`; `count`; every box orthonormal with `up == cross(right, forward)`; a two-segment digit's boxes meet at the hinge; the cradle-grip axes; the closing order (tip distance to the axis); rigid motion.
- `CarrierArmPose::holding`: for a settled default loadout the members holding a stowed gun are `holding` and an empty carrier's members are not; mid-switch, a member `carrierArmPoses` documents as folded is not `holding`; the large arm is `holding` exactly with a large weapon in its slot.
- `utilityGripperPose`: `grasp` is the arm's effector and `hub_center` lies on the last segment (collinear, `grasp_offset` from the end); one state per row of the grip table gives that row's grip; with an axis the gripper's `right` is parallel to the axis's component orthogonal to `forward`; with the arm along the axis the fallback gives finite orthonormal axes.
- `carrierGripperPoses`: same count and order as `carrierArmPoses`; per arm the grip of the table; the axis rule as above.
- Smoke scenario: for each suit a world from `testing/map_fixtures.hpp`, one agent with its default loadout stepped through `stepWorld`: a grenade windup and throw, then a weapon switch. At every tick every gripper has the documented `count` and orthonormal boxes; the utility gripper is cradle while `heldThrowableCenter` is engaged and open during the return; each pair member's grip equals its `holding`.
- Existing suites the coder touches and lists: `render/entity_effects_test.cc` and any test that reads `k_arm_hand_radius_scale`; `animation/carrier_arm_pose_test.cc` only to add `holding` expectations (no joint expectation changes).
- Must not be tested: the geometry ratios, the curl angles, colours, picture content, whether a digit overlaps the held object.

## Playtest steps

1. `./play`, third person (Z), each suit. Look at the back with stowed guns: every carrier arm ends in a small clamp closed on its gun; an empty carrier's clamps are open.
2. Charge and throw a grenade: the round sits between the utility arm's fingers, the hand opens as it leaves.
3. Grab and carry a flag: the fingers close around the pole.
4. Charge a deployable: it hangs from closed fingers.
5. Heavy with a large weapon: the large arm's hand is closed on the weapon's rail, at rest and drawn.
   - Wrong in any step: a gripper pointing back along its arm, digits through the hub, the held thing visibly away from the digits.

## Sequencing

Each step builds and passes `tools/run_tests.sh` and is one commit.

1. `gripper.hpp`, `utilityGripper`, `carrierGripper`, their `static_assert`s; `:gripper_test`.
2. `CarrierArmPose::holding`.
3. `gripper_pose.hpp`, target `:gripper`, its tests.
4. Renderers: 3D `addArm` and `addCarrierArms`, then 2D; delete `k_arm_hand_radius_scale`.
5. Gates; pictures.

Steps 1 and 2 are independent. Not parallel with any plan that edits `render/entity_effects.cpp`, `carrier_arm_pose.*` or `suit_geometry.hpp`.
The art critic judges criterion 9's pictures after the reviewer.

Orchestrator write-back: MAP.md (`modelling`: `gripper.hpp`; `animation`: `:gripper`), STATUS.md, PLAYTEST.md (the five steps).

## Out of scope / follow-ups

- Digits fitted to the held object (a grasp radius per item), with the weapon and item meshes.
- A short open-then-close beat when a pair member takes or releases a gun; today the grip switches with `holding`.
- The design language's "at least 4 segments plus a hand" utility arm; the arm has three segments by developer decision (fix-arms-part-deux).
- Next in the series: body animations (looking up and down, jet lean, ski crouch).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle (`gripper_pose.hpp` sits above `arm_pose.hpp`, `flag_pose.hpp`, `carrier_arm_pose.hpp`, `weapon_motion.hpp`; none includes it).
- [x] Simulation invariants in GUIDELINES.md hold (no simulation code changes).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
