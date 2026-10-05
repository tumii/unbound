# PLAN-joint-limits: a joint model and a coupled joint-limit table, generated at build time, that guarantees no self-clipping between limbs and trunk

Status: ready (runs after PLAN-mannequin-skeleton is merged; it reads that plan's core mannequin, `bodyPartOutsideMm` with its lower-bound property, `partsAdjacent` and `bodySelfOverlaps`)
High pair: yes (new kinematic model, rigorous bound derivations, a build-time generator with a performance budget)
Backlog source: docs/backlog/remodelling-prompt.md Step 1 ("the un-inflated, however shall be able to handle the desired motion range without clipping/artefacts"), refined in the planning session of 2026-10-05 (Step 1b of the player-model redesign).
Concept sources: the draft line above; developer, 2026-10-05: "if i move the upper arm, the lower arm motion may be more or less constrained ... we only need to fill one (large) table one time and are good for any animation we request form the skeleton then".
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Developer decisions (2026-10-05)

- J1 Rigorous and conservative. A table cell is allowed only if every pose in the cell is proven clip-free. Near the body, the allowed space therefore shrinks by the cell's movement bound (about 1 to 3 cm at the hand at the planned resolution).
- J2 Allowed = inside a human range-of-motion box AND clip-free. There are no backward elbows or knees.
- J3 Arms and legs get coupled tables. The trunk gets range boxes. Limb-vs-other-limb pairs (arm–arm, arm–leg, leg–leg) stay a pose-time check (`bodySelfOverlaps`).
- J4 This plan ships the API and a report only. No animation is clamped. Steps 3 and 5 adopt `clampToJointLimits`.
- J5 The trunk ranges are what body motion drives today: torso pitch and head pitch only, with no waist or head yaw or roll. Widening means editing the range constants; the build regenerates the table.

Planner decisions (engineering):
- P1 **Occupancy depends on two directions per limb.** Each limb part is rotationally symmetric about its own segment: the upper-arm or thigh capsule, the elbow or knee ball, the forearm or shin capsule. The hand and foot are replaced by a ball around the wrist or ankle that contains them at every wrist or ankle angle. So a limb's occupied space depends only on the upper-segment direction `u` and the lower-segment direction `v`, both in the parent bone's frame.
  - The table is a tree over the spherical coordinates of `u` and `v`. Their movement bounds are exact and tight: the wrist moves at most `L_upper·Δu + L_lower·Δv`.
  - Bend `φ` and hinge roll `ψ` are derived from `u` and `v`, and used only for the anatomy test.
- P2 **Hand and foot orientation is not limited** (the balls cover every orientation). Limiting the wrist and ankle is a follow-up if steps 3 and 5 need hands tighter to the body.
- P3 **The table is a build product, like the maps.** A generator `cc_binary` writes one binary file per suit through a genrule. Tests read it from the runfiles by its repo-relative path, as `maps/*.fpsmap` is read. The format is unversioned (GUIDELINES). Nothing ships it at runtime yet (J4).
- P4 **Trunk motion goes through `torsoSkeletonPose`.** The trunk's two angles are exactly the `BodyMotion` fields `torso_pitch` and `head_pitch`, and trunk poses for verification come from `torsoSkeletonPose` itself. There is no second trunk kinematics.

## Goal

One table per suit answers, for any skeleton pose: is every limb inside a human range of motion, and clear of the trunk for every trunk pose the limits allow? It also gives the nearest allowed pose. Steps 3 and 5 (arm keyframes, weapon handover, auxiliary arms) can then ask "is this pose clip-free?" in microseconds instead of testing the geometry, and clamp IK results into safe space. This is the "fill one table once, good for any animation" the developer asked for, made rigorous within the limits stated here.

## Scope

- In:
  - The joint-angle model: `TrunkAngles`, `LimbDirections`, `jointAngles` (pose → angles) and `limbJointsFrom` (angles → joints).
  - The anatomy domains and trunk ranges.
  - The rigorous movement bound and the envelope field.
  - The tree generator and its build-time genrule per suit.
  - The table format, parser and serializer.
  - `limbAllowed`, `withinJointLimits` and `clampToJointLimits`.
  - A rigor test (sampled poses inside allowed cells never clip).
  - A report of where today's driven poses fall.
- Out:
  - Clamping any animation (J4).
  - Wrist and ankle limits (P2).
  - Limb-vs-limb tables (J3).
  - Trunk yaw and roll (J5).
  - Runtime loading in the app.
  - Changes to the mannequin, body motion or arm IK.

## Current state

After PLAN-mannequin-skeleton:

- **Modelling** (`unbound/modelling/suit/`):
  - Core and drawn mannequin layers: `suitCoreBody`, `suitBody`.
  - `bodyPartOutsideMm` (`//unbound/modelling:body_solid`): exact for sphere, conic capsule and box; a lower bound for the ellipsoid. A positive value never exceeds the true distance.
  - `partsAdjacent`, `buildHand` (`wrist_to_palm`).
  - Bones and parents in `skeleton.hpp`.
- **Animation** (`src/unbound/animation/`):
  - `torsoSkeletonPose(state, aim_dir, motion)` in `body_motion.hpp`. This is the trunk's kinematics: pelvis `T`; the waist bend split `k_waist_abdomen_share` with edge pivots; the head pitched about the head joint by `-head_pitch`; neck, arms and hands rigid on the chest; legs from stride/drop/`foot_lift` through `solveTwoBone`.
  - `limbFrames` (`skeleton_frame.hpp`) rolls a limb's two bones with its hinge.
  - `posedSkeleton` and `detail::poseArm` (`skeleton_pose.hpp`) pose the arms.
  - `bodyPartPosesOn(state, pose, layer)` and `bodySelfOverlaps` (`body_overlap.hpp`).
- **Body motion drives** `torso_pitch` within `k_torso_look_down_share`/`k_torso_look_up_share` of the view pitch (at most about 14.8° down and 11.9° up at ±89°) and `head_pitch` within `k_head_look_limit` (50°) (`body_motion_drive.hpp`).
- **Baked assets:** `maps/BUILD.bazel` genrules run `//src/unbound/world:map_compile`, and tests list them in `data` and open `"maps/<name>.fpsmap"`.

## Design

### Frames and coordinates

- Parent frame: for arms, the posed chest bone `C`; for legs, the posed pelvis bone `P`. `(right, forward, up)` are its axes. Every angle below is in the parent frame.
- Mirror: a left limb is evaluated on its mirror image. Every position and direction relative to the parent has its `right` component negated, so one right-side table serves both sides, and equal coordinates mean mirror poses.
- Lateral axis `ℓ = +right`. For a unit direction `d`:
  - `θ(d) = acos(dot(d, ℓ)) ∈ [0°, 180°]`.
  - `α(d) = atan2(dot(d, forward), -dot(d, up))`, so `α = 0` points down, 90° forward, ±180° up, and -90° back.
  - Inverse: `d = cos θ ℓ + sin θ (sin α forward - cos α up)`.
  - The coordinate poles are `±ℓ` (straight out, straight in); cells there are merely small.
- Limb directions: `u = unit(elbow - shoulder)` (or knee - hip) and `v = unit(wrist - elbow)` (or ankle - knee). `LimbDirections = (θu, αu, θv, αv)`.
- Derived (anatomy only):
  - bend `φ = acos(dot(u, v)) ∈ [0°, 180°]`;
  - hinge `n = unit(cross(u, v))` when `sin φ >= k_limb_straight_sine`;
  - roll `ψ = atan2(dot(u, cross(n_ref, n)), dot(n_ref, n))`, where `n_ref(u) = R_{ℓ→u}(forward)`, the parent's `forward` carried by the shortest-arc rotation from `ℓ` to `u`. That rotation is defined everywhere except `u = -ℓ`, which the anatomy domain excludes.
  - `ψ_rest` is `ψ` of the suit's rest skeleton (computed, per suit and limb kind).

### Anatomy domains (J2; sources: AAOS normal range of motion — shoulder flexion 180°, extension 60°, rotation 70°/90°; elbow 0–145°; hip flexion 120°, extension 30°, abduction 45°, adduction 30°, rotation 45°/45°; knee 0–140°)

| Limb | `θu` | `αu` | bend `φ` | roll `ψ` (applies when `φ >= 5°`) |
|---|---|---|---|---|
| Arm | `[0°, 150°]` | `[-60°, 200°]` | `[0°, 145°]` | `[ψ_rest - 80°, ψ_rest + 80°]` |
| Leg | `[45°, 120°]` | `[-30°, 120°]` | `[0°, 140°]` | `[ψ_rest - 45°, ψ_rest + 45°]` |

`θv` spans `[0°, 180°]` and `αv` spans `[-180°, 180°)` (cyclic). The `v` domain is cut by the `φ` and `ψ` rules, not by a box. The roll window is what forbids backward elbows and knees: a reversed bend has `ψ` about 180° from `ψ_rest`.

### Trunk ranges (J5; constants in `joint_limits.hpp`)

- `k_torso_pitch_range = [-13°, +16°]`: today's driven extremes (`k_torso_look_up_share`·89°, `k_torso_look_down_share`·89°) rounded outward to whole degrees plus 1°.
- `k_head_pitch_range = [-51°, +51°]`: `k_head_look_limit` plus 1°.
- A trunk pose is in range when `torsoSkeletonPose`-consistent (below) and both angles lie in their ranges.

### Joint angles from a pose (`jointAngles`)

- `torso_pitch` is the signed pitch of the chest's axes relative to the pelvis's, about the pelvis's `right`. `head_pitch` is the signed pitch of the head's axes relative to the chest's, about the chest's `right`, positive up.
- `trunk_consistent` is true when all of the following hold within 1e-6 rad:
  - the abdomen's pitch is `torso_pitch * k_waist_abdomen_share`;
  - none of the three relative rotations has a yaw or roll component;
  - the neck's axes equal the chest's.
- Limb directions: per limb, from its three joints, mirrored for the left side.

### Pose from angles (`limbJointsFrom`)

- `elbow = shoulder + upper_length * u` and `wrist = elbow + lower_length * v`, with the shoulder (or hip) at its rest offset on the parent bone and the lengths taken from the rest skeleton.
- `clampToJointLimits` rebuilds the limb bones with `detail::limbFrames(parent, rest joints, new joints)`. The hand or foot frame is carried by the rotation that took the old forearm or shin frame to the new one, so its orientation relative to the forearm or shin is kept.

### Occupancy, envelope and the movement bound

- Limb solids (core layer) per limb:
  - static, checked once per suit: the shoulder or hip ball;
  - `u`-only: the upper capsule and the elbow or knee ball;
  - `u, v`: the lower capsule and the end ball of radius `R_end`.
  - `R_end` is the largest distance from the wrist joint to any point of the core `k_hand` ellipsoid (`wrist_to_palm` + its largest semi-axis), or from the ankle joint to any point of the core `k_foot` box and `k_ankle_joint` ball. It is taken from the rest offsets, rounded up to 1 mm.
- Trunk solids (core layer, never `k_backpack`), each checked only against limb solids it is not `partsAdjacent` to:
  - Arm, chest frame:
    - static: `k_yoke`, `k_chest`, `k_neck`;
    - moving with `head_pitch` only: `k_head`, `k_jaw`;
    - moving with `torso_pitch` only (the waist bend seen from the chest): `k_abdomen`, `k_pelvis`.
  - Leg, pelvis frame:
    - static: `k_pelvis`;
    - moving with `torso_pitch`: `k_abdomen`, `k_chest`, `k_yoke`, `k_neck`;
    - moving with both: `k_head`, `k_jaw`.
- Static trunk solids are tested exactly with `bodyPartOutsideMm`.
- Moving trunk solids go into an **envelope field**: a grid in the parent frame with spacing `k_envelope_cell_mm = 5`, over the union of the moving parts' bounding boxes across their ranges, grown by 50 mm. Each grid node stores a lower bound on its distance to every moving solid over the whole trunk range:
  - Each range is split into sub-intervals of `k_envelope_step_deg = 0.5°` (2° for the head range in the leg envelope).
  - Each moving solid is posed at each sub-interval centre through `torsoSkeletonPose` (zero motion except the angles).
  - Node value = `min over (sub-interval, solid) of (bodyPartOutsideMm at the node, mapped into the solid's bone frame) - sweep`. The sweep is the farthest distance of any point of the solid's bounding box from the pivot (the joint, or the waist bend's edge line for the abdomen and chest) times the sub-interval's half width in radians, summed over the angles that move it.
  - Lower bound at an arbitrary point `x` = node value at the nearest node minus `k_envelope_cell_mm·√3/2`. Both terms are valid because the true distance is 1-Lipschitz.
- **Clearance of a limb solid at a pose:**
  - Balls: the centre's lower bound must exceed the radius plus the movement bound.
  - Capsules: sample the axis at spacing at most 5 mm. At each sample `c_i`, the lower bound must exceed `R_i` plus the movement bound, where `R_i` is the largest axis radius within ±2.5 mm of the sample, divided by `cos β` (`sin β = |r_b - r_a| / |b - a|`), plus 2.5 mm.
  - "Lower bound" means the minimum of the exact static distances and the envelope field.
- **Movement bound of a node** (box of half-widths `hθu, hαu, hθv, hαv` in radians):
  - `s_u = hθu + hαu·S_u` and `s_v = hθv + hαv·S_v`, where `S` is the largest `sin θ` over the node's `θ` interval. They bound the angle between the centre's direction and any direction in the node.
  - A point on a `u`-only solid at distance `ρ` from the shoulder moves at most `ρ·s_u`.
  - A point on a `u, v` solid moves at most `L_upper·s_u + ρ_e·s_v`, with `ρ_e` its distance from the elbow (`L_lower + R_end` for the end ball's farthest point).
  - The bound must be stated with its derivation in the Doxygen and falsified by a test (Test contract).

### The tree

- The root grid covers `θu × αu` of the anatomy domain times the full `θv × αv` sphere:
  - arm: `θu` 15 cells of 10°, `αu` 26 of 10°, `θv` 18 of 10°, `αv` 36 of 10°;
  - leg: `θu` 15 of 5°, `αu` 15 of 10°, `θv` 18 of 10°, `αv` 36 of 10°.
- A node splits into 16 children by halving every dimension, down to `k_max_depth = 2` (finest arm cells 2.5°).
- A node's state is decided in this order:
  1. `k_blocked` when it is provably outside the anatomy. Every pose's `φ` lies outside the range (`φ_c ± (s_u + s_v)` outside it), or every pose with `φ >= 5°` has `ψ` outside the window. The `ψ` change bound is `(s_u + s_v)/sin φ_min + s_u/cos(θu_max/2)`.
  2. `k_blocked` when the centre pose overlaps a trunk solid with depth greater than the movement bound (proven all-blocked).
  3. `k_allowed` when it is provably inside the anatomy and every limb solid clears at the centre with the movement bound.
  4. Otherwise `k_split` while `depth < k_max_depth`, else `k_blocked` (conservative).
- Generation is deterministic. Root cells may be processed in parallel, but results are written in root order and children in fixed order: bit 0 the upper `θu` half, bit 1 the upper `αu` half, bit 2 `θv`, bit 3 `αv`.
- Budget, per suit on the developer machine:
  - at most 4,000,000 nodes per limb kind;
  - generation under 10 minutes wall time;
  - the generator prints both figures.
- Exceeding either is a stop condition (do not lower `k_max_depth` without the developer).

### File format (`<suit>.jlt`, little-endian, unversioned)

- Header: magic `"UBJL"`, `u8` suit, `u8` reserved ×3.
- Per limb kind (arm, then leg):
  - the domain (`θu`, `αu` intervals as 4 `f64` degrees);
  - root counts (4 `u16`) and the root cell sizes (4 `f64` degrees);
  - `u8` max depth, `u32` node count;
  - then the nodes as `u32` each: bits 0–1 the state (`0` blocked, `1` allowed, `2` split), bits 2–31 the index of the first of 16 contiguous children (0 unless split).
  - Root nodes come first, in row-major order with `θu` slowest and `αv` fastest.
- Trailer: the trunk ranges (4 `f64` degrees) and `ψ_rest` per limb kind (2 `f64` degrees), so the report can print what the table was built for.

### Build wiring

- `src/unbound/animation/BUILD.bazel`:
  - `cc_library :joint_angles` (`joint_angles.hpp`);
  - `:joint_limits` (`joint_limits.hpp`/`.cpp`: data types, ranges, parser/serializer, queries, clamp);
  - `:joint_limit_build` (`joint_limit_build.hpp`/`.cpp`: envelope field, movement bound, tree generator);
  - `cc_binary :joint_limit_gen` (`joint_limit_gen.cpp`, `joint_limit_gen <suit> <out.jlt>`);
  - `genrule`s `joint_limits_light_gen`, `_medium_gen`, `_heavy_gen` with outs `joint_limits_<suit>.jlt`, shaped like `maps/BUILD.bazel`'s;
  - `filegroup :joint_limit_tables`.
- Deps:
  - `:joint_angles` → `:skeleton_frame`, `:body_motion`, `//unbound/modelling:suit`;
  - `:joint_limits` → `:joint_angles`, `:skeleton_frame`;
  - `:joint_limit_build` → `:joint_limits`, `:body`, `:body_motion`, `//unbound/modelling:body_solid`, `//src/unbound/physics:types`.
- All edges stay inside `animation` or go to packages it already depends on. Run the dependency check and `unused_deps`.

### Public API sketch

```cpp
// src/unbound/animation/joint_angles.hpp

/// \brief The trunk's two driven angles (radians): `torso_pitch` the chest's pitch relative to the
///   pelvis (positive bending forward, `BodyMotion::torso_pitch`), `head_pitch` the head's relative
///   to the chest (positive looking up, `BodyMotion::head_pitch`).
struct TrunkAngles { double torso_pitch = 0.0; double head_pitch = 0.0; };

/// \brief A limb's two segment directions in its parent bone's frame, as spherical coordinates
///   about the lateral axis (degrees): `theta_*` the angle from `+right`, `alpha_*` the azimuth
///   (0 down, 90 forward, 180 up, -90 back) in `[-180, 180)`. `u` is the upper segment (shoulder to
///   elbow, hip to knee), `v` the lower (elbow to wrist, knee to ankle). A left limb's values are
///   those of its mirror image (`right` negated), so equal values mean mirror poses.
struct LimbDirections { double theta_u, alpha_u, theta_v, alpha_v; };

/// \brief The four limbs, in this order.
enum class Limb : U8 { k_left_arm, k_right_arm, k_left_leg, k_right_leg };

/// \brief A pose's joint angles. `trunk_consistent` is false when the pose's trunk is not one
///   `torsoSkeletonPose` produces (see `jointAngles`); `trunk` is then still filled from the chest
///   and head pitches.
struct JointAngles { TrunkAngles trunk; std::array<LimbDirections, 4> limbs; bool trunk_consistent; };

/// \brief The unit direction of spherical coordinates `(theta, alpha)` (degrees) in a frame with
///   axes `right`, `forward`, `up`: `cos θ right + sin θ (sin α forward - cos α up)`.
[[nodiscard]] Vec3<double> lateralDirection(double theta, double alpha, Vec3<double> const& right,
                                            Vec3<double> const& forward, Vec3<double> const& up);

/// \brief The joint angles of `pose` for `suit`.
/// \pre `suit` valid; every frame of `pose` orthonormal; every limb segment longer than 1e-9 mm.
/// \detail Trunk: `torso_pitch` the signed angle about the pelvis's `right` from the pelvis's
///   `up` to the chest's `up`; `head_pitch` the signed angle about the chest's `right` from the
///   chest's `forward` to the head's `forward`, positive when it tilts toward `up`.
///   `trunk_consistent` iff, within 1e-6 rad, the abdomen's pitch relative to the pelvis is
///   `torso_pitch * k_waist_abdomen_share`, the abdomen-pelvis, chest-abdomen and head-chest
///   relative rotations are pure rotations about the parent's `right`, and the neck's axes equal
///   the chest's. Limbs: `u`, `v` from the joints (`elbow - shoulder`, `wrist - elbow`; `knee -
///   hip`, `ankle - knee`) expressed in the parent (chest for arms, pelvis for legs), mirrored
///   for the left side, converted by the inverse of `lateralDirection` (`theta = acos(dot(d,
///   right))`, `alpha = atan2(dot(d, forward), -dot(d, up))`). For every pose
///   `torsoSkeletonPose` or `posedSkeleton` returns, `trunk_consistent` is true and `trunk`
///   equals the motion's `torso_pitch` and `head_pitch` within 1e-9.
[[nodiscard]] JointAngles jointAngles(suit::SuitType suit, SkeletonPose const& pose);

/// \brief The limb's derived bend `phi` (degrees, `[0, 180]`) and roll `psi` (degrees, `(-180,
///   180]`, see PLAN-joint-limits Design §Frames; `nullopt` when `sin phi < k_limb_straight_sine`).
struct LimbBend { double phi; std::optional<double> psi; };
/// \brief The bend of `d`. \pre `d` finite; `theta_u < 180`.
[[nodiscard]] LimbBend limbBend(LimbDirections const& d);

/// \brief The elbow and wrist (or knee and ankle) of limb `limb` for directions `d`, with the
///   shoulder (hip) at its rest offset on `parent`: `upper = shoulder + L_u u`, `lower = upper +
///   L_l v`, `L_u`, `L_l` the rest skeleton's segment lengths, `u`, `v` from `lateralDirection`
///   in `parent`'s axes (with `right` negated for a left limb).
/// \pre `suit` valid; `parent` orthonormal. \detail Inverse of `jointAngles`' limb part: for a
///   pose's own parent and directions it returns the pose's joints within 1e-6 mm.
[[nodiscard]] std::array<Vec3<Length>, 2> limbJointsFrom(suit::SuitType suit, Limb limb,
                                                         BoneFrame const& parent,
                                                         LimbDirections const& d);

// src/unbound/animation/joint_limits.hpp

/// \brief A closed angle interval in degrees.
struct AngleRange { double min; double max; };
inline constexpr AngleRange k_torso_pitch_range{-13.0, 16.0};
inline constexpr AngleRange k_head_pitch_range{-51.0, 51.0};
/// \brief The anatomy domain of a limb kind (PLAN-joint-limits Design §Anatomy domains).
struct LimbDomain { AngleRange theta_u, alpha_u, bend, roll_half_window; };
inline constexpr LimbDomain k_arm_domain{{0.0, 150.0}, {-60.0, 200.0}, {0.0, 145.0}, {80.0, 80.0}};
inline constexpr LimbDomain k_leg_domain{{45.0, 120.0}, {-30.0, 120.0}, {0.0, 140.0}, {45.0, 45.0}};
/// \brief Below this bend (degrees) the roll window does not apply (a nearly straight limb).
inline constexpr double k_roll_rule_min_bend = 5.0;
inline constexpr int k_max_depth = 2;

enum class LimitNodeState : U8 { k_blocked = 0, k_allowed = 1, k_split = 2 };

/// \brief One limb kind's tree (format: PLAN-joint-limits Design §File format).
struct LimbLimitTree {
    AngleRange theta_u, alpha_u;
    std::array<std::uint16_t, 4> root_counts;
    std::array<double, 4> root_cell_deg;
    std::uint8_t max_depth;
    std::vector<std::uint32_t> nodes;
    double roll_rest;  ///< psi_rest, degrees
};

/// \brief A suit's table: the arm and leg trees and the trunk ranges it was built for.
struct JointLimitTable { suit::SuitType suit; LimbLimitTree arm, leg; AngleRange torso_pitch, head_pitch; };

/// \brief The table in `bytes`, or `nullopt` when the bytes are not exactly one well-formed
///   table: wrong magic, an unknown suit, a truncated or overlong buffer, a node state 3, a split
///   node whose 16 children run past the node count or do not lie after it, a child index on a
///   non-split node, a max depth above 8. Pure.
[[nodiscard]] std::optional<JointLimitTable> parseJointLimitTable(std::span<std::byte const> bytes);
/// \brief The bytes of `table`; `parseJointLimitTable(serializeJointLimitTable(t)) == t`.
[[nodiscard]] std::vector<std::byte> serializeJointLimitTable(JointLimitTable const& table);

/// \brief Whether directions `d` lie in an allowed leaf of `tree`: false outside the root grid's
///   `theta_u`/`alpha_u` domain; `alpha_v` taken modulo 360 into `[-180, 180)`; a value exactly on
///   a cell boundary belongs to the upper cell (the last cell includes its upper end). O(depth).
[[nodiscard]] bool limbAllowed(LimbLimitTree const& tree, LimbDirections const& d);

/// \brief The verdict for one pose.
struct JointLimitCheck { bool trunk_ok; std::array<bool, 4> limb_ok; bool all_ok; };

/// \brief `trunk_ok` iff `jointAngles(table.suit, pose)` is `trunk_consistent` and both trunk
///   angles lie in the table's ranges (degrees, closed); `limb_ok[i]` iff `limbAllowed` of the arm
///   or leg tree for limb `i`; `all_ok` iff all five hold. The guarantee (PLAN-joint-limits
///   Design §Occupancy): when `all_ok`, no core limb solid overlaps a core trunk solid it is not
///   adjacent to; limb-vs-limb pairs are not covered (check `bodySelfOverlaps`). \pre as
///   `jointAngles`; `table` for the pose's suit.
[[nodiscard]] JointLimitCheck withinJointLimits(JointLimitTable const& table, SkeletonPose const& pose);

/// \brief `pose` moved into the limits. Trunk: unchanged when it is in range; otherwise the
///   result's trunk is `torsoSkeletonPose`'s for the clamped angles about the same pelvis frame
///   (inconsistent trunks are rebuilt from their extracted angles). Limbs: each limb not allowed
///   is moved to the allowed leaf nearest in the metric `D² = (L_u gθu)² + (L_u sin θu gαu)² +
///   (L_l gθv)² + (L_l sin θv gαv)²` (`g` the gap from the limb's coordinates to the leaf's
///   interval per dimension, cyclic for `alpha_v`; `sin` of the limb's own `theta`), its
///   coordinates clamped into that leaf's box, ties to the lower node index; joints from
///   `limbJointsFrom`, bones from `detail::limbFrames`, the hand or foot frame carried by the
///   lower bone's rotation. Allowed limbs keep their bones exactly. Result: `withinJointLimits(…)
///   .all_ok` (except limb-limb pairs, which it does not consider). Pure, deterministic.
/// \pre as `withinJointLimits`; the tree has at least one allowed leaf.
[[nodiscard]] SkeletonPose clampToJointLimits(JointLimitTable const& table, SkeletonPose const& pose);

// src/unbound/animation/joint_limit_build.hpp  (generator library; tests and the gen binary only)

/// \brief A tree node as an angle box (degrees): per dimension `(theta_u, alpha_u, theta_v,
///   alpha_v)` its interval.
struct LimitNodeBox { std::array<AngleRange, 4> range; };

/// \brief Which solids of a limb a movement bound is for.
enum class LimbSolidLevel : U8 { k_upper, k_lower };

/// \brief The largest distance (mm) any point of a limb solid can move between `box`'s centre
///   directions and any directions in `box`, for a point at `reach_mm` from the shoulder (hip)
///   when `level == k_upper`, or at `reach_mm` from the elbow (knee) when `k_lower`, with the
///   upper segment `upper_length_mm` long: `k_upper`: `reach_mm * s_u`; `k_lower`:
///   `upper_length_mm * s_u + reach_mm * s_v`; with `s_u = hθu + hαu * S_u`, `s_v = hθv + hαv *
///   S_v` in radians, `h` the half widths, `S` the largest `sin θ` over the box's `θ` interval
///   (1 when it contains 90°). Pure.
/// \pre every interval `min <= max`; `0 <= theta <= 180`; `reach_mm`, `upper_length_mm >= 0`.
/// \detail Derivation (keep in the header): two directions in one box differ by at most `hθ`
///   along a meridian plus `hα * sin θ` along a parallel, so by at most `s` in angle; a point
///   carried rigidly by a direction turning by `s` about its joint moves at most `ρ s`; the lower
///   segment's points ride the elbow (moved by at most `L_u s_u`) and turn with `v`.
[[nodiscard]] double nodeMovementBoundMm(LimitNodeBox const& box, LimbSolidLevel level,
                                         double reach_mm, double upper_length_mm);

/// \brief The suit's table, built as PLAN-joint-limits Design §The tree describes. Deterministic.
[[nodiscard]] JointLimitTable buildJointLimitTable(suit::SuitType suit);
```

## Acceptance criteria

For every suit:

- A1 `bazel build //...` bakes `joint_limits_{light,medium,heavy}.jlt` through the genrules. The generator is deterministic: two runs give byte-identical files.
- A2 Each limb tree has at most 4,000,000 nodes, and generation takes under 10 minutes per suit. Both figures are in the run log.
- A3 `jointAngles` round-trips: for every pose `torsoSkeletonPose` or `posedSkeleton` produce in the driven set, `trunk_consistent` holds, and `limbJointsFrom` of the extracted directions reproduces the joints within 1e-6 mm.
- A4 Rigor: every sampled pose inside allowed leaves, with trunk angles anywhere in their ranges, has no overlap between a limb solid and a non-adjacent trunk solid (core layer, `bodySelfOverlaps` at a 2 mm lattice, limb-vs-limb pairs ignored).
- A5 The rest pose of every suit is `all_ok`.
- A6 `clampToJointLimits` returns an `all_ok` pose for random poses (in and out of range), leaves allowed limbs and in-range trunks bit-identical, and is idempotent.
- A7 Report: the share of the driven set (PLAN-mannequin-skeleton's A6 states with arms at rest, and its held set) that is `all_ok` is printed per suit, limb and state family, and recorded in the run log. It is not asserted (J4).
- A8 No animation behaviour changes: no existing test is edited. Dependency and unused-deps checks pass, and `tools/run_tests.sh` is green.

## Test contract

Never pin a table literal: node counts, which cells are allowed, or `ψ_rest` values.

- **`lateralDirection` and its inverse:**
  - Classes: the poles (`θ = 0, 180`), the equator at `α ∈ {0, 90, ±180, -90}` (down, forward, up, back), and a generic direction.
  - Round trip within 1e-12 away from the poles. Unit length. Mirror: negating `right` maps `(θ, α)` to `(180 - θ, α)`.
- **`jointAngles`:**
  - Rest pose: trunk `(0, 0)`, consistent, and the limb directions of the rest joints.
  - `torsoSkeletonPose` with `torso_pitch` and `head_pitch` in and out of range: angles recovered within 1e-9.
  - A pose with a yawed head is inconsistent.
  - Left/right mirror poses give equal limb directions.
  - Heading invariance: turning the whole pose about world up changes nothing within 1e-9.
- **`limbBend`:** the straight limb gives `psi == nullopt`. A bend of 90° gives `phi = 90`. Reversing the bend plane changes `psi` by 180° (mod 360).
- **`limbJointsFrom`:** inverse of `jointAngles` (A3), segment lengths equal the rest lengths, the left side mirrors the right.
- **`parseJointLimitTable` / `serializeJointLimitTable`:**
  - Round trip on a small hand-built table and on each baked table.
  - Rejects: wrong magic, unknown suit, truncated by 1 byte, 1 extra byte, state 3, a child index past the end, a child index pointing backward, a child index on an allowed node, max depth 9. Each must return `nullopt`, never crash.
- **`limbAllowed`:**
  - On a hand-built two-level tree: inside an allowed root, inside a blocked root, inside each kind of child, on a cell boundary (upper cell), at the domain's upper end (included), outside the domain (false).
  - `alpha_v` 190 equals -170.
- **`withinJointLimits`:** trunk out of range by 1° (either angle) gives `trunk_ok` false. An inconsistent trunk gives false. A blocked limb gives false only at its index.
- **`clampToJointLimits`:** A6. On the hand-built tree, the clamp target is the documented nearest leaf (ties to the lower index), and the cyclic `alpha_v` gap is taken the short way round.
- **`nodeMovementBoundMm`, formula classes:** a zero-width box gives 0; a box containing `θ = 90°` uses `S = 1`; a box entirely near the pole uses its larger `sin θ`; `k_upper` ignores `upper_length_mm`.
- **`nodeMovementBoundMm`, falsification:** for 10,000 random nodes per limb kind at every depth and 100 random poses each, the measured largest displacement of the solid's sample points from the centre pose never exceeds the bound.
- **Envelope field, falsification:** at 100,000 random points in the field box and random trunk angles in range, the field's lower bound never exceeds the exact distance (`bodyPartOutsideMm` of the posed moving solids).
- **Rigor (A4),** a `size = "large"` test reading the baked files:
  - Per suit and limb kind, 20,000 random allowed leaves × 1 random pose inside each × 3 random trunk angle pairs in range.
  - Pose the limb with `limbJointsFrom` and `detail::limbFrames`, the trunk with `torsoSkeletonPose`.
  - Assert no limb-trunk overlap per `bodySelfOverlaps(…, k_core, 2.0)`, ignoring limb-limb and adjacent pairs.
- **Rest (A5)** and **report (A7).**
- **Smoke:** load all three baked files from the runfiles (`"src/unbound/animation/joint_limits_<suit>.jlt"`). Run `withinJointLimits` and `clampToJointLimits` on the posed skeleton of each frame of a `stepWorld` scenario (three suits walking, skiing, looking at ±89°, holding guns). Everything is finite and every clamped pose is `all_ok`.
- **Must not be tested:** node counts, which specific cells are allowed or blocked, the exact `ψ_rest`, generation time (logged, not asserted), the range constants' values.

## Playtest steps

None. The plan changes nothing a player sees (J4). The art critic gets no shots.

## Sequencing

1. **Joint angles (green).** `:joint_angles` with `lateralDirection`, `jointAngles`, `limbBend` and `limbJointsFrom`, plus tests.
2. **Table types (green).** `:joint_limits` data types, ranges and domains, parser/serializer, `limbAllowed` and `withinJointLimits`, with tests on hand-built trees.
3. **Generator library (green).**
   - `:joint_limit_build`: envelope field, `nodeMovementBoundMm`, `buildJointLimitTable`.
   - Falsification tests for the bound and the field. Run them on a reduced root grid; the test helper takes a depth argument.
4. **Bake (green).**
   - `:joint_limit_gen`, the three genrules and `:joint_limit_tables`.
   - Measure node counts and time (A2); stop if over budget.
5. **Clamp (green).** `clampToJointLimits` with tests.
6. **Rigor, rest, report, smoke (green).** The A4 large test, A5, the A7 report and the smoke test.

Not parallel with any plan touching `body_motion.hpp`, `skeleton_frame.hpp` or `unbound/modelling/suit/`. Must start after PLAN-mannequin-skeleton has merged.

Stop conditions:
- (1) A2's budget is exceeded.
- (2) A4 finds an overlap. That means a bound is wrong; do not loosen the test.
- (3) The rest pose is not `all_ok` for some suit. The mannequin's rest clearances are too thin for the conservative bound. Report the limb, the trunk solid and the margin; the fix is a mannequin tuning knob, which is the developer's call.

## Out of scope / follow-ups

- Steps 3 and 5 adopt `clampToJointLimits` for arm keyframes, IK results and the handover. The app then needs runtime loading of the baked file through `platform` paths.
- Wrist and ankle limits (hand and foot orientation as table dimensions), if the hand ball's conservatism bites in step 3's holds.
- Limb-vs-limb tables (two-handed holds: left forearm vs right hand).
- Trunk yaw and roll and head yaw and roll (J5). Widening the ranges is a constant edit; making arms exact against a moving waist would key the arm tree by trunk state (rejected for now as too large).
- An adaptive depth of 3 near the body if the 2.5° cells prove too conservative for the holds (measure with A7 first).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (AAOS ROM table, body-motion constants, engineering budgets named).
- [x] No new dependency edge violates MAP.md; all new targets live in `animation` and reach only packages it already depends on.
- [x] Simulation invariants untouched (presentation only, no sim reads it).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
