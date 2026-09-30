# PLAN-skeleton-joint-tree: a joint tree under the suit body, with one frame per bone

Status: ready (start only after PLAN-animation-split is merged; every path below is the post-rename path)
High pair: no
Backlog source: none. The developer decided on 2026-09-30 that the planning conversation is the draft. His words, quoted:
- "Then plan to improve the "bone structure" to be more human-like, improve fidelity (esp. hands w/ fingers, arm with grippers) to prepare for more movements"
- "looking straight up and down are core gameplay mechanics and in the current rigid setup are not possible without clipping"
- "what is NOT fine is that modelling gets deeper dependencies ... and never any floating-point versions."
- Plan cut, asked and answered 2026-09-30: "Three plans": "1) Joint tree with a frame per bone, same look as today. 2) Human proportions, with every derived value recomputed. 3) Hands with three finger groups and grippers on the robotic arms."
Concept sources: none read or changed. (`csvs/unbound - numbers - armors.csv` "heigth [m]" 1.8 / 2 / 2.2 stays the source of the suit heights the existing proportions respect.)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask.

## Goal

The suit body gets a skeleton: 17 named bones in a parent tree, each with a rest joint in `//unbound/modelling` (integer mm) and a posed frame (origin plus three axes) in `//src/unbound/animation`.
Every drawn body part is placed through its bone's frame.
Today the body is a flat list of parts placed from the heading, so nothing but the arms can move; the later plans (human proportions, hands, look pitch, walking, death debris, meshes) all need a bone to move and a frame to hang a mesh on.
The picture does not change in this plan.

## Scope

- In:
  - A data leaf `unbound/modelling/suit/body_proportions.hpp` (the proportions and landmarks, moved out of `body.hpp`).
  - `unbound/modelling/suit/skeleton.hpp`: `Bone`, the parent tree, mirroring, the rest joints built from `BodyProportions`.
  - `bodyPartBones` in `body.hpp`: which bone carries each body part. `buildBody` takes its joint positions from the skeleton (one source).
  - `SuitGeometry::skeleton` and `suitSkeleton`.
  - `src/unbound/animation/skeleton_pose.hpp` (`:skeleton`): `BoneFrame`, `SkeletonPose`, `restSkeletonPose`, `posedSkeleton`, `bonePoint`.
  - `bodyPartPosesOn` in `animation/body_pose.hpp`; `bodyPartPoses` and `posedBodyPartPoses` are reimplemented on it with the same results.
- Out (non-goals and follow-ups):
  - No proportion, size or position changes. No new body part. No finger, no gripper (plans 2 and 3 of the cut above).
  - No new motion: legs, torso and head stay at rest; only the arms move, exactly as `humanArmPoses` moves them today.
  - No clavicle, toe or spine bones beyond the 17 listed.
  - Thrusters, the utility arm root, the carrier arm roots and the hand-over and swing anchors keep their body-frame placement. They get a bone when the chest first moves (the body-animation plan).
  - `humanArmPoses`, `carrierArmPoses`, `armPose`, the weapon poses and everything in `physics/` are not touched.
  - No renderer change: both backends keep consuming `BodyPartPoses`.
  - No floating point and no new dependency in `//unbound/modelling`.

## Current state

- `unbound/modelling/suit/body.hpp`: `BodyPartShape`, `BodyPartKind`, `BodySide`, `BodyPart`, `BodyProportions`, `BodyLandmarks`, `bodyLandmarks`, `backpackHalfRightAt`, `buildBody` (26 parts: 6 centre, 10 per side, left before right). Joint positions are computed inside `detail::rightSideParts` and `buildBody`.
- `unbound/modelling/suit/suit_geometry.hpp`: `SuitGeometry` (one constexpr row per suit, `k_suit_geometries`), `suitGeometry`, `suitBody`; per-row invariants are `static_assert`ed through `detail::suitGeometryRowHolds` / `detail::bodyHolds`.
- `src/unbound/animation/body_pose.hpp` (`:body`): `BodyPartPose`, `BodyPartPoses`, `bodyPartPoses(state, aim_dir)` (every part placed by `detail::bodyPoint` at the heading), `posedBodyPartPoses(state, aim, now)` (the same, with the arm parts overwritten from `humanArmPoses`).
- `src/unbound/animation/human_arm_pose.hpp` (`:human_arm`): `humanArmPoses` returns shoulder, elbow, wrist per arm. A `k_ready` arm is the static pose of `suitBody`; every other arm is a two-bone solve with segment lengths `upper_arm_length` and `forearm_length`. The rest segments are `upper_arm_length * sqrt(1/25 + 2401/2500)` and `forearm_length * sqrt(1 + 1/100)` long, so rest and solved lengths differ by up to about 0.5 %. This plan's frames must not assume equal lengths (see "Design").
- `src/unbound/animation/body_frame.hpp`: `detail::bodyPoint(state, heading, offset)`.
- `physics/weapon_pose.hpp`: `detail::headingBasis(aim_dir)` gives `horizontal` (unit, horizontal part of the aim) and `right`; for the aim `(1, 0, 0)`, `horizontal = (1, 0, 0)` and `right = (0, -1, 0)`.
- Consumers of `BodyPartPoses`: `render/entity_effects.cpp` (`addSuitBody`, `addFirstPersonArms`), `render/renderer.cpp` (2D). Consumers of `suitBody`: `human_arm_pose.hpp` (`detail::sideBodyPoint`, `detail::handRadius`), clearance tests in `animation/`.
- STATUS.md sections: "PLAN-suit-body-model", "PLAN-held-weapon-poses". No ISSUES.md entry is closed by this plan.

## Design

### Bones

17 bones, in this order (a parent always precedes its children, so one forward pass poses the tree):

| Index | `Bone` | Parent | Rest joint in the body frame `(right, forward, up)` |
|---|---|---|---|
| 0 | `k_pelvis` | none | `(0, 0, L.hip_up)` |
| 1 | `k_abdomen` | `k_pelvis` | `(0, 0, L.hip_up)` |
| 2 | `k_chest` | `k_abdomen` | `(0, 0, L.chest_center_up - chest_half.up)` |
| 3 | `k_neck` | `k_chest` | `(0, 0, L.chest_top)` |
| 4 | `k_head` | `k_neck` | `(0, 0, eye_height - head_radius / 2)` |
| 5, 8 | `k_left_upper_arm`, `k_right_upper_arm` | `k_chest` | `(-/+shw, 0, shoulder_up)` |
| 6, 9 | `k_left_forearm`, `k_right_forearm` | the upper arm | `(-/+shw, upper_arm_length / 5, shoulder_up - upper_arm_length * 49 / 50)` |
| 7, 10 | `k_left_hand`, `k_right_hand` | the forearm | `(-/+(shw - forearm_length / 10), elbow.forward + forearm_length, elbow.up)` |
| 11, 14 | `k_left_thigh`, `k_right_thigh` | `k_pelvis` | `(-/+hhw, 0, L.hip_up)` |
| 12, 15 | `k_left_shin`, `k_right_shin` | the thigh | `(-/+hhw, 20, knee_up)` |
| 13, 16 | `k_left_foot`, `k_right_foot` | the shin | `(-/+hhw, 0, ankle_up)` |

`L = bodyLandmarks(p)`, `shw = shoulder_half_width`, `hhw = hip_half_width`.
These are exactly the joint positions `buildBody` computes today; no value changes.
`k_pelvis` and `k_abdomen` share a joint on purpose: the pelvis is the root that later plans move and tilt as a whole (crouch, lean), the abdomen turns about the waist relative to it.
The rest orientation of every bone is the body frame's axes (no per-bone rest rotation); a posed bone is its joint's world position plus three unit axes.

### Which bone carries which part

| `BodyPartKind` | `bone` (places `a`, a sphere or box centre) | `end_bone` (places a segment's `b`) |
|---|---|---|
| `k_head`, `k_visor` | `k_head` | `k_head` |
| `k_neck` | `k_neck` | `k_head` |
| `k_chest`, `k_backpack` | `k_chest` | `k_chest` |
| `k_abdomen` | `k_abdomen` | `k_abdomen` |
| `k_shoulder_joint` | upper arm | upper arm |
| `k_upper_arm` | upper arm | forearm |
| `k_elbow_joint` | forearm | forearm |
| `k_forearm` | forearm | hand |
| `k_hand` | hand | hand |
| `k_hip_joint` | thigh | thigh |
| `k_thigh` | thigh | shin |
| `k_knee_joint` | shin | shin |
| `k_shin` | shin | foot |
| `k_foot` | foot | foot |

A capsule or cylinder is drawn joint to joint: its `a` is on its bone's joint and its `b` on its end bone's joint.
This is why a segment has two bones: the posed elbow and wrist come from `humanArmPoses` and the rest and solved segment lengths differ slightly, so placing `b` by rotating a rest offset would miss the joint by up to 1.4 mm.
With two bones, every arm part lands exactly where it does today.

### Files and dependency direction

- New `unbound/modelling/suit/body_proportions.hpp`: `BodyProportions`, `BodyLandmarks`, `bodyLandmarks`, `backpackHalfRightAt`, moved verbatim from `body.hpp`.
- New `unbound/modelling/suit/skeleton.hpp`: includes `body_proportions.hpp`. `Bone`, `k_bone_count`, `boneParent`, `mirroredBone`, `Skeleton`, `buildSkeleton`.
- `body.hpp`: includes `skeleton.hpp` (so every existing includer still sees the proportions). Gains `BodyPartBones` and `bodyPartBones`. `detail::rightSideParts` and `buildBody` read the joints from `buildSkeleton(p, eye_height)` and no longer compute them.
- `suit_geometry.hpp`: `SuitGeometry` gains `Skeleton skeleton`, filled by `makeSuitGeometry` with `buildSkeleton(in.body_proportions, in.eye_height)`; `suitSkeleton(t)`. `detail::bodyHolds` gains the clauses listed on `suitSkeleton` below.
- All three headers belong to the existing `//unbound/modelling:suit` target; its `deps` do not change. New test target `//unbound/modelling:skeleton_test` (deps: `:suit`, `:frame_offset`, `//unbound/common:*`, gtest only).
- New `src/unbound/animation/skeleton_pose.hpp`, target `//src/unbound/animation:skeleton` (header-only; deps `:body_frame`, `:human_arm`, `//src/unbound/core`, `//src/unbound/physics:types`, `//unbound/modelling:frame_offset`, `//unbound/modelling:suit`). It must not include `body_pose.hpp`.
- `animation/body_pose.hpp` (`:body`) includes `skeleton_pose.hpp`; `:body` gains the dep `:skeleton`.
- No new package edge: `animation -> modelling`, `animation -> physics`, `animation -> core` exist. No edge into `animation` is added.

Threads, config, bindings, wire and map formats: untouched. The simulation does not read any of this.

### Numbers

| Value | Where | Source |
|---|---|---|
| 17 bones | `k_bone_count` | engineering: the smallest tree that gives every existing part a pivot and the later plans a waist, neck and ankle |
| joint formulas | `buildSkeleton` | moved from `buildBody` unchanged (PLAN-suit-body-model) |
| `1e-6` mm | tolerance in the `bodyPartPoses` contract | engineering: the placement sums in a different order than before; the codebase's existing pose contracts use the same bound |
| `1e-12` | the "same direction" and "opposite direction" thresholds in `posedSkeleton` | engineering: unit-vector rounding |

### Public API sketch

```cpp
// unbound/modelling/suit/skeleton.hpp

/// \brief The bones of a suit's skeleton. The order is the pose order: a bone's parent always has
///   a smaller value. Left bones come before their right twins.
enum class Bone : U8 {
    k_pelvis,
    k_abdomen,
    k_chest,
    k_neck,
    k_head,
    k_left_upper_arm,
    k_left_forearm,
    k_left_hand,
    k_right_upper_arm,
    k_right_forearm,
    k_right_hand,
    k_left_thigh,
    k_left_shin,
    k_left_foot,
    k_right_thigh,
    k_right_shin,
    k_right_foot,
    k_count  ///< sentinel (must stay last)
};

/// \brief Number of bones (`Bone::k_count` as a size).
inline constexpr std::size_t k_bone_count = 17;

/// \brief The parent of `bone`: `nullopt` for `k_pelvis`; `k_pelvis` for `k_abdomen` and both
///   thighs; `k_abdomen` for `k_chest`; `k_chest` for `k_neck` and both upper arms; `k_neck` for
///   `k_head`; the upper arm for a forearm, the forearm for a hand, the thigh for a shin, the shin
///   for a foot (same side). A parent's value is always smaller than its child's.
/// \pre `bone != Bone::k_count`.
[[nodiscard]] constexpr std::optional<Bone> boneParent(Bone bone);

/// \brief `bone`'s twin on the other side: left and right swapped for arm and leg bones, `bone`
///   itself for `k_pelvis`, `k_abdomen`, `k_chest`, `k_neck`, `k_head`. Its own inverse.
/// \pre `bone != Bone::k_count`.
[[nodiscard]] constexpr Bone mirroredBone(Bone bone);

/// \brief A suit's rest skeleton: `joint[b]` is the pivot of bone `b` in the body frame (origin at
///   the feet, `right`/`forward` along the horizontal heading, `up` world up), integer mm. Every
///   bone's rest axes are the body frame's.
struct Skeleton {
    std::array<FrameOffsetMm, k_bone_count> joint;
    constexpr bool operator==(Skeleton const&) const = default;
};

/// \brief The rest skeleton of `proportions` for a suit whose eye is `eye_height` above the feet.
///   Pure, constexpr, integer arithmetic (`/` truncates toward zero).
/// \detail With `L = bodyLandmarks(proportions)`, `shw = shoulder_half_width`, `hhw =
///   hip_half_width`, as `(right, forward, up)`:
///   - `k_pelvis` and `k_abdomen`: `(0, 0, L.hip_up)`.
///   - `k_chest`: `(0, 0, L.chest_center_up - chest_half.up)` (the chest box's bottom face).
///   - `k_neck`: `(0, 0, L.chest_top)`. `k_head`: `(0, 0, eye_height - head_radius / 2)`.
///   - right upper arm (the shoulder): `(shw, 0, shoulder_up)`; right forearm (the elbow): `(shw,
///     upper_arm_length / 5, shoulder_up - upper_arm_length * 49 / 50)`; right hand (the wrist):
///     `(shw - forearm_length / 10, elbow.forward + forearm_length, elbow.up)`.
///   - right thigh (the hip): `(hhw, 0, L.hip_up)`; right shin (the knee): `(hhw, 20, knee_up)`;
///     right foot (the ankle): `(hhw, 0, ankle_up)`.
///   - every left joint is `mirroredAcrossRight` of `joint[mirroredBone(b)]`.
///   Every centre bone has `right == 0` and `forward == 0`.
[[nodiscard]] constexpr Skeleton buildSkeleton(BodyProportions const& proportions,
                                               MilliMeterI32 eye_height);
```

```cpp
// unbound/modelling/suit/body.hpp

/// \brief The bones that carry one body part: `bone` places `a` (a sphere's or box's centre, a
///   segment's start), `end_bone` places a capsule's or cylinder's `b`. For a sphere or box
///   `end_bone == bone`.
struct BodyPartBones {
    Bone bone;
    Bone end_bone;
    constexpr bool operator==(BodyPartBones const&) const = default;
};

/// \brief The bones of the part `kind` on `side`.
/// \pre `side == k_center` exactly for `k_head`, `k_visor`, `k_neck`, `k_chest`, `k_abdomen`,
///   `k_backpack`; `k_left` or `k_right` for every other kind. Anything else is undefined.
/// \detail `k_head`, `k_visor`: `{k_head, k_head}`. `k_neck`: `{k_neck, k_head}`. `k_chest`,
///   `k_backpack`: `{k_chest, k_chest}`. `k_abdomen`: `{k_abdomen, k_abdomen}`. On `side` (its
///   upper arm, forearm, hand, thigh, shin, foot): `k_shoulder_joint`: `{upper arm, upper arm}`;
///   `k_upper_arm`: `{upper arm, forearm}`; `k_elbow_joint`: `{forearm, forearm}`; `k_forearm`:
///   `{forearm, hand}`; `k_hand`: `{hand, hand}`; `k_hip_joint`: `{thigh, thigh}`; `k_thigh`:
///   `{thigh, shin}`; `k_knee_joint`: `{shin, shin}`; `k_shin`: `{shin, foot}`; `k_foot`: `{foot,
///   foot}`. The left side's bones are `mirroredBone` of the right side's.
[[nodiscard]] constexpr BodyPartBones bodyPartBones(BodyPartKind kind, BodySide side);
```

`buildBody` keeps its signature, order and every documented value. Its `\detail` gains one sentence: "The joint positions are `buildSkeleton(proportions, eye_height)`'s: every capsule and cylinder has `a == joint[bones.bone]` and `b == joint[bones.end_bone]`, and every `k_*_joint` sphere and `k_hand` has `a == joint[bones.bone]`, with `bones = bodyPartBones(kind, side)`."

```cpp
// unbound/modelling/suit/suit_geometry.hpp

/// \brief `suitGeometry(t).skeleton`: `buildSkeleton(body_proportions, eye_height)` of `t`.
/// \pre as `suitGeometry`.
/// \detail Per suit (static_asserted on `k_suit_geometries`), with `body = suitBody(t)` and
///   `bones = bodyPartBones(part.kind, part.side)` for each part:
///   - every capsule and cylinder part has `a == joint[bones.bone]` and `b ==
///     joint[bones.end_bone]`;
///   - every `k_shoulder_joint`, `k_elbow_joint`, `k_hand`, `k_hip_joint` and `k_knee_joint` part
///     has `a == joint[bones.bone]`;
///   - every left joint is `mirroredAcrossRight` of its `mirroredBone` twin;
///   - every joint's `up` is in `[0, describe(t).height]`.
[[nodiscard]] constexpr Skeleton const& suitSkeleton(suit::SuitType t);
```

```cpp
// src/unbound/animation/skeleton_pose.hpp

/// \brief One posed bone in world space: `origin` is its joint; `right`, `forward`, `up` are unit,
///   mutually orthogonal, and right-handed in the body-frame sense (`cross(right, forward) ==
///   up`).
struct BoneFrame {
    Vec3<Length> origin{};
    Vec3<double> right{};
    Vec3<double> forward{};
    Vec3<double> up{};
};

/// \brief Every bone of one suit, indexed by `Bone`.
struct SkeletonPose {
    std::array<BoneFrame, k_bone_count> bones{};
};

/// \brief The world point of `local`, an offset from the bone's joint along the bone's axes:
///   `frame.origin + frame.right * local.right + frame.forward * local.forward + frame.up *
///   local.up`. `bonePoint(frame, {})` is `frame.origin` exactly.
[[nodiscard]] inline Vec3<Length> bonePoint(BoneFrame const& frame, FrameOffsetMm local);

/// \brief `state`'s skeleton at rest, facing the horizontal heading of `aim_dir`.
/// \pre `aim_dir` unit; `state.suit_type` valid.
/// \detail With `h = detail::headingBasis(aim_dir)` and `j = suitSkeleton(state.suit_type).joint`,
///   every bone `b` has `origin = detail::bodyPoint(state, h, j[b])` (that is `feet + h.right *
///   j[b].right + h.horizontal * j[b].forward + (0, 0, 1) * j[b].up` with `feet =
///   state.body.position`), `right = h.right`, `forward = h.horizontal`, `up = (0, 0, 1)`. For
///   `aim_dir == (1, 0, 0)`: `right = (0, -1, 0)`, `forward = (1, 0, 0)` and `origin = feet +
///   (j[b].forward, -j[b].right, j[b].up)`. Pitch-invariant: only the heading of `aim_dir`
///   matters, and a near-vertical `aim_dir` takes `headingBasis`'s fallback and stays finite.
///   Translating `state.body.position` translates every origin and leaves every axis unchanged.
[[nodiscard]] inline SkeletonPose restSkeletonPose(PlayerState const& state,
                                                   Vec3<double> const& aim_dir);

/// \brief `state`'s skeleton for `aim` at `now`: the rest skeleton with both arms posed by
///   `humanArmPoses(state, aim, now)`.
/// \pre as `humanArmPoses` (`aim.frame` unit; `state.slots.current < k_inventory_slot_count`;
///   `state.suit_type` valid).
/// \detail Let `R = restSkeletonPose(state, aim.frame)` and `A = humanArmPoses(state, aim, now)`.
///   - `k_pelvis`, `k_abdomen`, `k_chest`, `k_neck`, `k_head` and the six leg bones equal `R`'s
///     (origin and axes, exactly).
///   - Per side, with `arm` that side's `HumanArmPose`: the upper arm's `origin` is
///     `arm.shoulder`, the forearm's `arm.elbow`, the hand's `arm.wrist`, each exactly.
///   - Arm axes. For the upper arm, `d0 = unit(R.forearm.origin - R.upper_arm.origin)` (its rest
///     direction) and `d1 = unit(arm.elbow - arm.shoulder)`; for the forearm, `d0 =
///     unit(R.hand.origin - R.forearm.origin)` and `d1 = unit(arm.wrist - arm.elbow)`. The bone's
///     axes are `R`'s axes turned by the shortest rotation that takes `d0` onto `d1` (about
///     `cross(d0, d1)`, by the angle between them). When `|d1 - d0| < 1e-12` the axes are exactly
///     `R`'s. When `dot(d0, d1) < -1 + 1e-12` (opposite) the rotation is a half turn about `R`'s
///     `right`. The hand's axes equal its forearm's.
///   Consequences: every frame is orthonormal and right-handed; an arm whose hold is `k_ready`
///   has all three of its bones equal to `R`'s (origins within 1e-9 mm, axes exactly); for every
///   arm, `forearm.origin - upper_arm.origin` is parallel to the upper arm's axes applied to its
///   rest direction, and likewise for the forearm. The roll of an arm bone about its own segment
///   is whatever the shortest rotation gives; no other roll is promised.
///   Heading covariance and translation: as `humanArmPoses`. Pure.
[[nodiscard]] inline SkeletonPose posedSkeleton(PlayerState const& state, WeaponAim const& aim,
                                                TickPoint now);
```

```cpp
// src/unbound/animation/body_pose.hpp

/// \brief The body parts of `state`'s suit placed on `pose`, in `suitBody` order.
/// \pre `state.suit_type` valid; every frame of `pose` orthonormal.
/// \detail For each part of `suitBody(state.suit_type)`, with `bones = bodyPartBones(part.kind,
///   part.side)`, `j = suitSkeleton(state.suit_type).joint`, `F = pose.bones[bones.bone]` and `E =
///   pose.bones[bones.end_bone]` (`x - y` of two `FrameOffsetMm` is componentwise):
///   - `kind`, `side`, `shape` and `radius` are the part's.
///   - `a = bonePoint(F, part.a - j[bones.bone])`.
///   - capsule or cylinder: `b = bonePoint(E, part.b - j[bones.end_bone])`, which is `E.origin`
///     for every part of `suitBody` (a segment ends on its end bone's joint).
///   - sphere or box: `b` is the feet, `state.body.position` (unchanged legacy field).
///   - box: `box.center = a`, `box.right = F.right`, `box.forward = F.forward`, `box.up = F.up`,
///     `box.half_extents = weaponFrameVec(part.half_extents)`, `taper_bottom_half_right` the
///     part's; every other shape leaves `box` default and `taper_bottom_half_right` zero.
///   `count == k_body_part_max`.
[[nodiscard]] inline BodyPartPoses bodyPartPosesOn(PlayerState const& state,
                                                   SkeletonPose const& pose);
```

`bodyPartPoses(state, aim_dir)` becomes `bodyPartPosesOn(state, restSkeletonPose(state, aim_dir))`.
Its Doxygen keeps every property it has (order, count, pitch invariance, rigidity under heading rotation and translation, box axes `heading.right` / `heading.horizontal` / world up) and states the placement as: "every point is `detail::bodyPoint(state, heading, offset)` of the part's body-frame offset, within 1e-6 mm."

`posedBodyPartPoses(state, aim, now)` becomes `bodyPartPosesOn(state, posedSkeleton(state, aim, now))`.
Its Doxygen keeps its statements: per side, `k_upper_arm` is the capsule shoulder to elbow, `k_elbow_joint` the sphere at the elbow, `k_forearm` the capsule elbow to wrist, `k_hand` the sphere at the wrist, each exactly `humanArmPoses`' points; every other part equals `bodyPartPoses(state, aim.frame)`'s; when both arms are `k_ready` the result equals `bodyPartPoses(state, aim.frame)` within 1e-6 mm.

## Acceptance criteria

1. `unbound/modelling/suit/body_proportions.hpp` and `skeleton.hpp` exist; `body.hpp` no longer defines `BodyProportions`, `BodyLandmarks`, `bodyLandmarks` or `backpackHalfRightAt`, and no joint position formula appears in `body.hpp` (it reads `buildSkeleton`).
2. `suitBody(t)` is value-identical to before for the light, the medium and the heavy suit: a `static_assert` or test compares every field of every part against the documented `buildBody` formulas, and `git diff` shows no change to any number in `k_suit_geometry_inputs`.
3. The `suitSkeleton` invariants hold for the light, the medium and the heavy suit by `static_assert`.
4. `//unbound/modelling:suit`'s `deps` are unchanged; no `double` or `float` appears in lines added under `unbound/modelling/`; `scripts/check_structural_deps.sh` assertion 8 passes.
5. For the light, the medium and the heavy suit, at every tested state: `posedBodyPartPoses` places each arm part exactly on `humanArmPoses`' shoulder, elbow and wrist, and every other part within 1e-6 mm of where it was before this plan.
6. `render/entity_effects.cpp` and `render/renderer.cpp` are not modified, or only in include lines.
7. Nothing under `src/unbound/physics/` is modified; `//src/unbound/physics:replay_test` passes with no fixture regenerated.
8. `bazel build //...`, `tools/run_tests.sh` and `scripts/dependency-graph.sh --check` pass; `scripts/dependency_rules.txt` gains no edge line.
9. Scene-viewer pictures of one standing and one weapon-switching scene per suit (light, medium, heavy), taken before and after at 1280x720 and 1920x1080, show no difference by eye.

## Test contract

Relations only; never a joint coordinate as a literal.

- `boneParent` (`//unbound/modelling:skeleton_test`):
  - `k_pelvis` has none; every other bone has one.
  - For every bone with a parent, the parent's value is smaller.
  - The stated parent of each of the 16 non-root bones.
  - `boneParent(mirroredBone(b)) == mirroredBone(*boneParent(b))` for every arm and leg bone.
  - `Bone::k_count` is a precondition violation; not tested.
- `mirroredBone`: its own inverse for every bone; the five centre bones map to themselves; every arm and leg bone maps to a different bone.
- `buildSkeleton`, for each suit's `body_proportions` and `eye_height` from `suitGeometry`:
  - centre joints have `right == 0` and `forward == 0`;
  - every left joint is `mirroredAcrossRight` of its twin;
  - `k_pelvis` and `k_abdomen` share a joint;
  - heights increase strictly along `k_abdomen`, `k_chest`, `k_neck`, `k_head`, and decrease strictly along thigh, shin, foot;
  - the elbow is below the shoulder and the wrist forward of the elbow (the ready pose);
  - equals `suitSkeleton(t)`.
  - Usable in a constant expression (one `static_assert`).
- `bodyPartBones`: for every part of `suitBody(t)` on every suit, a sphere or box has `end_bone == bone`; a capsule or cylinder has `a == joint[bone]` and `b == joint[end_bone]` and `boneParent(end_bone) == bone`; a left part's bones are `mirroredBone` of its right twin's. A side kind with `k_center` (or a centre kind with a side) is undefined; not tested.
- `bonePoint` (`//src/unbound/animation:skeleton_pose_test`): the zero offset gives the origin exactly; one offset per axis moves along that axis by that length; linear in the offset.
- `restSkeletonPose`, per suit:
  - for `aim_dir == (1, 0, 0)`: axes and origins as documented;
  - two aims of the same heading and different pitch give the same pose; a vertical aim gives finite values;
  - translating the body translates every origin and no axis;
  - rotating the heading by an angle rotates every origin about the vertical through the feet and every axis by that angle.
- `posedSkeleton`, per suit and for states covering each `HandHold` (ready, grip with a side arm, grip plus steady with a small or medium gun, laser, melee mid-swing, reload) and one mid-switch state:
  - torso, head and leg bones equal `restSkeletonPose(state, aim.frame)`;
  - arm origins equal `humanArmPoses`' shoulder, elbow, wrist exactly;
  - every frame is orthonormal and right-handed within 1e-9;
  - each upper arm and forearm maps its rest direction onto its posed direction (within 1e-9);
  - the hand's axes equal its forearm's;
  - a `k_ready` arm equals the rest pose.
  - The opposite-direction branch: a test may construct it only through public inputs; if no public state reaches it, it is not tested.
- `bodyPartPosesOn`: on the rest pose it equals `bodyPartPoses` (same call path, exact); on a pose with one bone translated, exactly the parts whose `bone` or `end_bone` is that bone move; a box on a rotated bone takes the bone's axes. `count` is `k_body_part_max`.
- `bodyPartPoses` and `posedBodyPartPoses`: the existing suites in `animation/body_pose_test.cc` and `animation/human_arm_pose_test.cc` stay the contract. Where they compare a non-arm point for exact equality with a hand-computed sum, the coder changes the comparison to the documented 1e-6 mm and lists each changed test for the tester to audit. Arm points stay exact.
- Smoke scenario: for each suit, a world from `testing/map_fixtures.hpp` with one agent and its default loadout is stepped through `stepWorld` for a weapon switch and one shot; at every tick `posedBodyPartPoses` has `k_body_part_max` parts, its arm parts sit on `humanArmPoses`' points, and `posedSkeleton`'s frames are orthonormal.
- Must not be tested: joint coordinates or proportions as literals, the 17 as a literal other than through `k_bone_count == toUnderlying(Bone::k_count)`, the roll of an arm bone, internals of `detail::`.

## Playtest steps

1. `./play`, local game, third person (Z). For each of the three suits: stand, turn, look up and down, switch through every weapon slot, reload the pistol and the shotgun, swing the melee weapon, turn the laser on (V).
   - Correct: bodies, arms and hands look and move exactly as before the merge.
   - Wrong: any body part detached, doubled, rotated or offset; a box (chest, pack, foot, visor) tilted; an arm segment not meeting its joint sphere.
2. First person: the forearm, hand and wrist laser box sit where they did.

## Sequencing

Each step builds and passes `tools/run_tests.sh` on its own and is one commit.

1. `body_proportions.hpp`: move the four declarations; `body.hpp` includes it; add the header to `//unbound/modelling:suit`.
2. `skeleton.hpp` with `Bone`, `k_bone_count`, `boneParent`, `mirroredBone`, `Skeleton`, `buildSkeleton`; `body.hpp` includes it, gains `BodyPartBones` / `bodyPartBones`, and `buildBody` reads the joints from `buildSkeleton`. `:skeleton_test`.
3. `SuitGeometry::skeleton`, `suitSkeleton`, the new `static_assert` clauses.
4. `animation/skeleton_pose.hpp`, target `:skeleton`, `:skeleton_pose_test`.
5. `bodyPartPosesOn`; `bodyPartPoses` and `posedBodyPartPoses` on it; `:body` gains `:skeleton`; adjust and list the existing comparisons.
6. `scripts/dependency-graph.sh --check`; the before and after pictures of criterion 9.

Steps 1 to 3 touch only `unbound/modelling/`; steps 4 and 5 only `src/unbound/animation/`.
Not parallel with any plan that edits `body.hpp`, `suit_geometry.hpp`, `body_pose.hpp` or `animation/BUILD.bazel`.

Orchestrator write-back: MAP.md (`modelling` paragraph: the two new headers, `suitSkeleton`; `animation` section: `:skeleton`), STATUS.md.

## Out of scope / follow-ups

- Next plan of the cut: human proportions. The skeleton gets anthropometric joint positions scaled by suit height; bulk comes from limb and torso thickness; the hit capsule stays (developer, 2026-09-30: "Keep capsule, narrow body"; the capsule radii are revisited in their own plan once the meshes exist). Every value derived from the proportions by a documented rule (carrier segment lengths, `idle_tilt_back`, the left-shoulder firing offset, the hand-over reach) is recomputed. Firing points may move.
- Third plan of the cut: hands with three finger groups (thumb, index, one block of three); the utility arm and the heavy's large arm end in two fingers plus an opposing thumb, two segments each; the small and medium carrier pairs end in a two-jaw clamp (developer, 2026-09-30).
- The roll of arm bones and a palm direction for the hand are defined by the hands plan.
- Thrusters, arm roots, carrier roots and the hand-over and swing anchors need a bone when the chest first moves (body-animation plan).
- `humanArmPoses`' ready pose could read `suitSkeleton` instead of `suitBody` part centres (`detail::sideBodyPoint`); equivalent today, left alone.
- `BodyPartPose::b` being "the feet" for spheres and boxes is a legacy field value; drop it when the renderers stop reading `b` for those shapes.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle (`skeleton.hpp` -> `body_proportions.hpp`; `body.hpp` -> `skeleton.hpp`; `skeleton_pose.hpp` -> `human_arm_pose.hpp`, never `body_pose.hpp`).
- [x] Simulation invariants in GUIDELINES.md hold (no simulation code changes).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
