/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "src/unbound/animation/joint_limits.hpp"
#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/modelling/suit/body.hpp"

// How a suit's joint-limit table is built: the
// rigorous movement bound of a tree node, the envelope field of the trunk parts that move with the
// trunk angles, and the tree generator. Used by the generator binary (`joint_limit_gen`) and tests
// only; nothing in the game links it.
//
// Coordinates. A limb kind's parent frame is the chest bone (arms) or the pelvis bone (legs) of a
// trunk posed by `torsoSkeletonPose`; a point's parent coordinates `(x, y, z)` are its offsets in
// mm from that bone's origin along its `right`, `forward`, `up`. Every limb is evaluated as the
// right limb (a left limb is its mirror image, and the trunk is mirror-symmetric).
namespace unbound {

/// \brief The root grid of one limb kind: cell counts and sizes (degrees) per dimension
///   `(theta_u, alpha_u, theta_v, alpha_v)`; it covers `limbDomain(kind)`'s `theta_u`, `alpha_u`
///   and the full `v` sphere.
struct LimbRootGrid {
    std::array<std::uint16_t, 4> counts;
    std::array<double, 4> cell_deg;
};

/// \brief The arm's root grid: 15 x 26 x 18 x 36 cells of 10 degrees.
inline constexpr LimbRootGrid k_arm_root_grid{{15, 26, 18, 36}, {10.0, 10.0, 10.0, 10.0}};

/// \brief The leg's root grid: 15 cells of 5 degrees in `theta_u`, then 15 x 18 x 36 of 10.
inline constexpr LimbRootGrid k_leg_root_grid{{15, 15, 18, 36}, {5.0, 10.0, 10.0, 10.0}};

/// \brief The root grid of `kind`. Pure.
[[nodiscard]] constexpr LimbRootGrid const& limbRootGrid(LimbKind kind) {
    return kind == LimbKind::k_arm ? k_arm_root_grid : k_leg_root_grid;
}

/// \brief The envelope field's node spacing (mm).
inline constexpr double k_envelope_cell_mm = 5.0;

/// \brief The width of the trunk-angle sub-intervals the envelope field samples (degrees).
inline constexpr double k_envelope_step_deg = 0.5;

/// \brief The head-pitch sub-interval width in the leg's envelope field (degrees).
inline constexpr double k_leg_envelope_head_step_deg = 2.0;

/// \brief How far the envelope field's box reaches beyond every moving trunk part (mm).
inline constexpr double k_envelope_margin_mm = 50.0;

/// \brief The largest value an envelope node stores (mm): farther nodes store this.
inline constexpr double k_envelope_cap_mm = 300.0;

/// \brief The largest spacing of the samples along a limb capsule's axis (mm).
inline constexpr double k_capsule_sample_spacing_mm = 5.0;

/// \brief The trunk parts of the core layer that are rigid in `kind`'s parent frame: arm `k_yoke`,
///   `k_chest`, and `k_neck` when `k_look_neck_share == 0` (the neck then never leaves the chest's
///   frame); leg `k_pelvis`. Pure.
[[nodiscard]] std::span<BodyPartKind const> staticTrunkParts(LimbKind kind);

/// \brief The trunk parts of the core layer that move in `kind`'s parent frame with the trunk
///   angles: arm `k_head`, `k_jaw` (head pitch), `k_abdomen`, `k_pelvis` (torso pitch), and
///   `k_neck` (head pitch) when `k_look_neck_share > 0`; leg `k_abdomen`, `k_chest`, `k_yoke`
///   (torso pitch), `k_neck`, `k_head`, `k_jaw` (both; the neck with head pitch only when
///   `k_look_neck_share > 0`). A part is in exactly one of the two lists of a kind or in neither.
///   The backpack is never a trunk part. No limb part is `partsAdjacent` to any of them. Pure.
[[nodiscard]] std::span<BodyPartKind const> movingTrunkParts(LimbKind kind);

/// \brief Which solids of a limb a movement bound is for.
enum class LimbSolidLevel : U8 { k_upper, k_lower };

/// \brief The largest distance (mm) any point of a limb solid can move between `box`'s centre
///   directions and any directions in `box`, for a point at `reach_mm` from the shoulder (hip)
///   when `level == k_upper`, or at `reach_mm` from the elbow (knee) when `k_lower`, with the
///   upper segment `upper_length_mm` long: `k_upper`: `reach_mm * s_u`; `k_lower`:
///   `upper_length_mm * s_u + reach_mm * s_v`; with `s_u = hθu + hαu * S_u`, `s_v = hθv + hαv *
///   S_v` in radians, `h` the half widths of the box's intervals, `S` the largest `sin θ` over the
///   box's `θ` interval (1 when it contains 90). Pure.
/// \pre every interval `min <= max`; `0 <= theta <= 180`; `reach_mm`, `upper_length_mm >= 0`.
/// \detail Derivation. Two directions in one box differ by at most `hθ` along a meridian (from
///   the centre's `θ` to the other's at the centre's `α`) plus `hα sin θ` along the parallel at the
///   other's `θ`, an arc no shorter than the great circle between its ends, so the angle between
///   the centre direction and any direction in the box is at most `s`. A point carried rigidly by
///   a direction turning by `s` about its joint (the shortest-arc rotation) moves along a chord of
///   at most `ρ s`. The upper segment's solids turn about the shoulder with `u`. The lower
///   segment's solids ride the elbow, which moves by at most `L_u s_u`, and turn about it with
///   `v`. Each limb solid is rotationally symmetric about its own segment (the hand or foot is
///   replaced by a ball about the wrist or ankle), so the directions alone fix where it is.
[[nodiscard]] double nodeMovementBoundMm(LimitNodeBox const& box, LimbSolidLevel level,
                                         double reach_mm, double upper_length_mm);

/// \brief The radius (mm) of the ball about the wrist (arm) or ankle (leg) that holds the core hand
///   or foot at every hand or foot orientation: the largest distance from the joint's rest
///   position to a point of the core `k_hand` ellipsoid (its centre's distance plus its largest
///   semi-axis), or of the core `k_foot` box (its outer corners, the wider of its top and bottom
///   half widths) and `k_ankle_joint` ball, rounded up to whole mm. Pure.
/// \pre `suit` valid.
[[nodiscard]] double limbEndRadiusMm(suit::SuitType suit, LimbKind kind);

/// \brief The extra distance (mm) a limb's segments may differ from their rest lengths in a pose
///   the table covers, per segment `[upper, lower]`: for the arm `|rest length - upper_arm_length|`
///   and `|rest length - forearm_length|` of the body proportions (the lengths `humanArmPoses`
///   solves with), for the leg `[0, 0]` (`torsoSkeletonPose` keeps the rest lengths). Pure.
/// \pre `suit` valid.
[[nodiscard]] std::array<double, 2> limbLengthSlackMm(suit::SuitType suit, LimbKind kind);

/// \brief A grid of lower bounds on the distance to `kind`'s moving trunk parts over the whole
///   trunk range. `origin_mm` is node `(0, 0, 0)` in parent
///   coordinates, `count` the nodes per axis, spaced `k_envelope_cell_mm`; `values` row-major with
///   `x` fastest. `torso_pitch`, `head_pitch`: the ranges it covers (degrees).
struct EnvelopeField {
    LimbKind kind;
    std::array<double, 3> origin_mm;
    std::array<std::int64_t, 3> count;
    std::vector<double> values;
    AngleRange torso_pitch;
    AngleRange head_pitch;
};

/// \brief The envelope field of `kind` for `suit` over the trunk ranges `torso_pitch` and
///   `head_pitch` (degrees). Deterministic (threads write disjoint nodes).
/// \pre `suit` valid; each range `min <= max`.
/// \detail Each range is split into sub-intervals of `k_envelope_step_deg` (the head range of the
///   leg's field into `k_leg_envelope_head_step_deg`; the last may be shorter); a range of zero
///   width is one sub-interval. Each moving part is posed in the parent frame at every
///   sub-interval centre (pairs of centres for the angles that move it) through `torsoSkeletonPose`
///   (zero motion except the two angles and `neck_pitch = lookNeckPitch` of the head pitch) and its
///   bone's frame, as `bodySelfOverlaps` poses the core
///   layer. The sweep of a part over a sub-interval is `Σ c_k h_k` over the angles that move it,
///   `h_k` the sub-interval's half width in radians and `c_k` the largest speed (mm per radian)
///   of any corner of the part's rest bounding box: the abdomen turns on the pelvis about the
///   bottom edge of the abdomen box (`A`, front or back) at `k_waist_abdomen_share`, the chest on
///   the abdomen about the bottom edge of the chest box (`E`) at `1 - k_waist_abdomen_share`, the
///   head about the head joint (`H`) at 1 per `head_pitch`.
///   The neck turns on the chest about the neck joint (`N`) at `k_look_neck_share` per
///   `head_pitch` and carries the head joint, so a neck point moves at `k_look_neck_share` times
///   its distance to `N`, and a head or jaw point at its distance to `H` plus `k_look_neck_share
///   * |H - N|`. Under the torso's turn the neck's swing, at most `s = k_look_neck_share * max(0,
///   -head_pitch.min)` radians, puts a neck point up to `s` times its distance to `N`, and a head
///   or jaw point up to `s * |H - N|`, farther from the chest's pivot line than at rest; those
///   distances enter the torso speeds. A part's speed under a joint it is not
///   rigid with is bounded through the triangle inequality by its distance to its own joint plus
///   the (invariant) distances between the joint lines. The inner box is the union of every posed
///   bounding box grown by its sweep; the grid covers it grown by `k_envelope_margin_mm`. A node's
///   value is the minimum of `k_envelope_cap_mm` and, over every moving part and sub-interval,
///   `bodyPartOutsideMm` of the posed part at the node minus the sweep (a combination is skipped
///   when its bounding sphere proves it cannot lower the minimum).
[[nodiscard]] EnvelopeField buildEnvelopeField(suit::SuitType suit, LimbKind kind,
                                               AngleRange torso_pitch, AngleRange head_pitch);

/// \brief A lower bound (mm) on the distance from parent-frame point `p_mm` to every moving trunk
///   part of `field.kind`, for every pair of trunk angles in the field's ranges (0 inside a part
///   counts as distance 0; a value at or below 0 says nothing). Inside the grid: the nearest node's
///   value minus `k_envelope_cell_mm * sqrt(3) / 2`. Outside the grid: `k_envelope_margin_mm` plus
///   the distance from `p_mm` to the grid's box. Both are lower bounds because the distance is
///   1-Lipschitz and the grid's box holds every moving part grown by the margin. Pure.
[[nodiscard]] double envelopeLowerBoundMm(EnvelopeField const& field, Vec3<double> const& p_mm);

/// \brief The threshold (degrees) on a node's `beta_max = min(180, angle(u0, u_c) + s_u)` (the
///   angle from the roll reference `u0` to the node's centre `u_c`, plus the node's `u` spread
///   `s_u`) at or above which `buildLimbLimitTree` does not bound the node's roll: an engineering
///   margin before the reference's singular antipode at 180.
inline constexpr double k_roll_bound_cutoff_deg = 179.0;

/// \brief The tree of `kind` for `suit` with splits down to `max_depth` (`k_max_depth` for the
///   baked tables). Deterministic; uses every hardware thread.
/// \pre `suit` valid; `0 <= max_depth <= k_max_file_depth`.
/// \detail The roots are `limbRootGrid(kind)` over `limbDomain(kind)` and the `v` sphere, in the
///   `LimbLimitTree` order; a split node's 16 children follow in `limitChildBox` order, the
///   children of the roots' subtrees laid out root by root, each subtree breadth first.
///   Limb solids (core layer, right limb, parent coordinates): the shoulder (hip) ball, fixed;
///   the upper capsule and the elbow (knee) ball, moved by `u`; the lower capsule and the end
///   ball of radius `limbEndRadiusMm` about the wrist (ankle), moved by `u` and `v`; the joints
///   `S` (the rest offset of the shoulder or hip on the parent), `S + L_u u`, `+ L_l v` with the
///   rest lengths. Trunk solids: `staticTrunkParts`, exact (`bodyPartOutsideMm`), and
///   `movingTrunkParts` through `buildEnvelopeField` over `k_torso_pitch_range` and
///   `k_head_pitch_range` (`envelopeLowerBoundMm`; outside the field's grid, where the box bound
///   is not enough, the exact `bodyPartOutsideMm` at every sub-interval minus its sweep); each limb
///   solid is checked only against trunk solids it is not `partsAdjacent` to (the end ball as
///   `k_hand` or `k_foot`). The lower bound at a point is the least of these.
///   Movement of a point (mm): `nodeMovementBoundMm` at the point's reach (from `S` for the upper
///   solids, from the elbow or knee for the lower ones; `L_l + R_end` for the end ball), plus
///   `limbLengthSlackMm`'s upper slack, and for the lower solids its lower slack too.
///   Clearance of a limb solid at the node's centre: a ball's centre lower bound exceeds its
///   radius plus its centre's movement; a capsule is sampled along its axis at spacing at most
///   `k_capsule_sample_spacing_mm`, and at each sample the lower bound exceeds the movement plus
///   `R_i / cos β + 2.5`, `R_i` the largest axis radius within 2.5 mm of the sample and `sin β =
///   |r_b - r_a| / |b - a|`.
///   Anatomy (degrees; `φ`, `ψ` of `limbBend(kind, ·)`, `s_u`, `s_v` the node's direction spreads
///   of `nodeMovementBoundMm`, `e = s_u + s_v`): the bend interval is `[φ_c - e, φ_c + e]`
///   clipped to `[0, 180]`; where it reaches `rollRuleMinBend(kind)`, `ψ` lies within `e_ψ =
///   asin(e / sin φ_min) + s_u / cos(β_max / 2)` of `ψ_c` (cyclically), with `sin φ_min` the
///   least `sin φ` over the bend interval from `rollRuleMinBend(kind)` up and `β_max = min(180,
///   angle(u0, u_c) + s_u)`, `u0` the direction of `rollReference(kind)` and `u_c` the node's
///   centre `u`. The roll is unbounded (the roll rule decides nothing: the node is neither blocked
///   nor allowed by it, so it splits, and is blocked at `max_depth`) when `e >= sin φ_min`, the
///   centre is straight (`ψ_c` absent) or `β_max >= k_roll_bound_cutoff_deg`.
///   Roll bound derivation. `ψ` is the angle about `u` from
///   `n_ref(u) = R_{u0->u}(right)` to the hinge `n = unit(cross(u, v))`. Moving from the centre
///   `(u_c, v_c)` to `(u, v)` in the node: (a) carry `v_c` with `u` by the shortest-arc
///   rotation from `u_c` to `u` (angle `δ <= s_u`, which keeps the hinge's angle about `u`
///   relative to the carried reference); the carried `v_c'` is within `δ` of `v_c`, so `v` is
///   within `s_v + δ <= e` of `v_c'`. The hinge's azimuth about `u` is the azimuth of `v` around
///   `u`; at the sample's bend `φ >= φ_min` (polar distance from `u`), a displacement of `v` by
///   at most `e` changes that azimuth by at most `asin(e / sin φ_min)` (for `e < sin φ_min`); (b)
///   the reference turns: `R_{u0->u}` is the rotation by `β = angle(u0, u)` about
///   `unit(cross(u0, u))`, i.e. parallel transport of the tangent vector `right` (orthogonal to
///   `u0`) along the great circle from `u0`; between two directions `u_c`, `u` at most `δ <= s_u`
///   apart and both within `β_max` of `u0`, the two transported vectors, compared about `u` after
///   the shortest-arc carry from `u_c` to `u`, differ by the holonomy of the geodesic triangle
///   `(u0, u_c, u)`, which is its area, at most `δ tan(β_max / 2) <= δ / cos(β_max / 2)`. The
///   bound is the old one with `β` measured from `u0` instead of from `+right`; the generator
///   library's roll-bound falsification test checks it.
///   Node state, in order: `k_blocked` when every pose's bend exceeds the domain's, or every pose
///   bends at least `rollRuleMinBend(kind)` with a roll outside the window; `k_blocked` when the
///   centre of a capsule axis sample or a joint ball lies inside a trunk solid (static, or moving
///   at trunk angles `(0, 0)`) by more than that point's movement (`-bodyPartOutsideMm` is a lower
///   bound on the depth); `k_allowed` when the bend and the roll lie in the domain for every pose,
///   the centre passes `limbWithinAnatomy(kind, centre, roll_rest)` (implied by the former; the
///   one definition of the anatomy) and every moving limb solid clears; else `k_split` below
///   `max_depth`, `k_blocked` at it. A
///   split node whose 16 children all end as leaves of one state is stored as a leaf of that state
///   (every pose of the node lies in one of the children, so `limbAllowed` answers the same). When
///   the shoulder (hip) ball does not clear every non-adjacent trunk part over the whole trunk
///   range (exact distances at the envelope sub-intervals, minus their sweeps), every root is
///   `k_blocked`. `roll_rest` is `limbBend(kind, ·)` of the rest limb.
[[nodiscard]] LimbLimitTree buildLimbLimitTree(suit::SuitType suit, LimbKind kind, int max_depth);

/// \brief The suit's table: `buildLimbLimitTree` of the arm and the leg at `k_max_depth`, the
///   trunk ranges `k_torso_pitch_range` and `k_head_pitch_range`. Deterministic.
/// \pre `suit` valid.
/// \detail The guarantee: for every pose whose limb directions lie in an
///   allowed leaf, whose trunk angles lie in the ranges (`torsoSkeletonPose`-consistent), whose
///   shoulders and hips sit at their rest offsets on the parent and whose segments are within
///   `limbLengthSlackMm` of the rest lengths, no core limb solid overlaps a core trunk solid it is
///   not adjacent to.
[[nodiscard]] JointLimitTable buildJointLimitTable(suit::SuitType suit);

}  // namespace unbound
