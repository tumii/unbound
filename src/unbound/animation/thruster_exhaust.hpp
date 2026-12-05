/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <functional>
#include <optional>
#include <span>

#include "src/unbound/animation/thruster_clearance.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/thruster.hpp"
#include "unbound/modelling/suit/thruster_field.hpp"
#include "unbound/modelling/suit/thruster_placement.hpp"

// The rest-pose exhaust geometry the firing table and the pack shell share: the cube-face grid of
// exhaust directions and each cell's representative, the jet directions and the forbidden cones of
// a role, and the sampled check that an exhaust column clears a solid. The table and the firing
// rule over it are animation/thruster_firing.hpp. Pure; never read by the simulation.
namespace unbound {

/// \brief The extra clearance (mm) a flame keeps from every obstacle (`flameObstaclePart`):
///   `k_thruster_exhaust_margin` (modelling/suit/thruster.hpp) in mm.
inline constexpr double k_thruster_clearance_margin_mm =
    static_cast<double>(k_thruster_exhaust_margin.numerical_value_in(mm));

namespace detail {

/// \brief The step (mm) between `flameObstaclePart`'s sample points.
inline constexpr double k_exhaust_sample_step_mm = 10.0;

}  // namespace detail

/// \brief The grid cell of the direction `d` (bone axes `(x, y, z) = (right, forward, up)`).
/// \pre `d` non-zero (it need not be unit). A zero `d` gives an unspecified cell.
/// \detail `N = k_thruster_clearance_cells_per_edge`. The major axis `m` is the axis of the
///   largest `|d_m|` (a tie goes to the earlier of x, y, z); face `f = 2 m + (d_m < 0 ? 1 : 0)`.
///   `(u, v)` are the other two components in axis order, divided by `|d_m|` (so in [-1, 1]);
///   `i = min(N - 1, floor((u + 1) / 2 * N))`, `j` likewise from `v`; the cell is `f N^2 + i N +
///   j`, in `[0, k_thruster_clearance_cells)`. Scaling `d` by a positive factor keeps the cell.
///   `N` is odd, so each face's middle cell is centred on its axis (straight down is a cell
///   centre) and negating `x` maps cells onto cells except on a cell boundary (`u` or `v` at `-1 +
///   2 k / N`, where the floor takes the upper cell). Pure.
[[nodiscard]] std::size_t thrusterClearanceCell(Vec3<double> const& d);

/// \brief The unit centre direction of `cell`: the face's major component `+-1`, `u = -1 + (2 i +
///   1) / N`, `v = -1 + (2 j + 1) / N`, normalised. `thrusterClearanceCell` of it returns `cell`.
/// \pre `cell < k_thruster_clearance_cells`.
[[nodiscard]] Vec3<double> thrusterClearanceCellCenter(std::size_t cell);

/// \brief False for `k_upper_arm`, `k_elbow_joint`, `k_forearm`, `k_hand` (the arms move, so the
///   rest-pose table does not treat them as obstacles); true for every other kind, `k_backpack`
///   included.
[[nodiscard]] constexpr bool isThrusterObstacle(BodyPartKind kind) {
    return kind != BodyPartKind::k_upper_arm && kind != BodyPartKind::k_elbow_joint &&
           kind != BodyPartKind::k_forearm && kind != BodyPartKind::k_hand;
}

/// \brief Whether a part of `kind` blocks the flame of an orb of `role`: `isThrusterObstacle(kind)`
///   and not (`isHeelThruster(role)` and `kind == k_foot`): a heel orb's flame passes the boots,
///   which are carved for it; the shin, ankle joint and every other non-arm part still block.
[[nodiscard]] constexpr bool isThrusterObstacle(BodyPartKind kind, ThrusterRole role) {
    return isThrusterObstacle(kind) && !(isHeelThruster(role) && kind == BodyPartKind::k_foot);
}

/// \brief Whether a part of `kind` blocks the exhaust of an orb of `role` along `exhaust` (the
///   parts' frame): `isThrusterObstacle(kind, role)`, except that for a main role
///   (`isMainThruster`) a leg part (`k_thigh`, `k_knee_joint`, `k_shin`, `k_ankle_joint`,
///   `k_foot`) does not block an exhaust with `exhaust.y > 0` and `exhaust.z < 0` (forward and
///   down: the legs are not a blocker for the mains' down-forward jets; the hip joint and the
///   pelvis still block). Strict inequalities: `exhaust.y == 0` or `exhaust.z == 0` blocks.
///   Scale-invariant in `exhaust`. Pure, constexpr.
/// \todo ISSUE 26-11-25-16 Legs do not move forward for the mains' down-forward jets; flames pass
/// the legs
[[nodiscard]] constexpr bool isThrusterObstacle(BodyPartKind kind, ThrusterRole role,
                                                Vec3<double> const& exhaust) {
    bool const leg = kind == BodyPartKind::k_thigh || kind == BodyPartKind::k_knee_joint ||
                     kind == BodyPartKind::k_shin || kind == BodyPartKind::k_ankle_joint ||
                     kind == BodyPartKind::k_foot;
    bool const down_forward = exhaust.y > 0.0 && exhaust.z < 0.0;
    return isThrusterObstacle(kind, role) && !(isMainThruster(role) && leg && down_forward);
}

/// \brief Whether the orb of role `other` blocks the exhaust of an orb of role `role` along
///   `exhaust` (`role`'s bone axes): true, except that for a main role (`isMainThruster(role)`) a
///   heel orb (`isHeelThruster(other)`) does not block an exhaust with `exhaust.y > 0` and
///   `exhaust.z < 0`. The heel orbs ride the feet, and the legs are not a blocker for the mains'
///   forward-and-down jets (`isThrusterObstacle(kind, role, exhaust)`, the same sign test).
///   Strict inequalities: `exhaust.y == 0` or `exhaust.z == 0` blocks. Every other pair (a heel or
///   shoulder or waist `role`, any non-heel `other`) blocks. Scale-invariant in `exhaust`. Pure,
///   constexpr.
/// \todo ISSUE 26-11-25-16 Legs do not move forward for the mains' down-forward jets; flames pass
/// the legs
[[nodiscard]] constexpr bool isThrusterOrbObstacle(ThrusterRole role, ThrusterRole other,
                                                   Vec3<double> const& exhaust) {
    bool const down_forward = exhaust.y > 0.0 && exhaust.z < 0.0;
    return !(isMainThruster(role) && isHeelThruster(other) && down_forward);
}

/// \brief The lowest index in `parts` of an obstacle (`isThrusterObstacle`) that the exhaust column
///   of an orb at `center` (mm, same frame as `parts`) with ball `radius`, along unit `exhaust`, of
///   length `length`, comes too close to; `nullopt` when it clears every obstacle (an empty span
///   included). Arm parts are never reported.
/// \pre `exhaust` unit; `length >= 0`.
/// \detail Samples `a_k = min(10 k, length)` for `k = 0, 1, ...` up to and including `length`
///   (so `length == 0` samples only the outlet, `a_0 = 0`), points `p_k = center + exhaust *
///   (k_pod_outlet_depth_share * r + a_k)` (`r = radius`), and for every sample the exhaust radius
///   `f_k = k_pod_outlet_radius_share * r` (a column of the exhaust's width over the whole
///   `length`, not the drawn cone of `thrusterFlameRadiusMm`); part `j` is too close iff
///   `bodyPartOutsideMm(parts[j], p_k) < f_k + k_thruster_clearance_margin_mm` for some `k`
///   (equality clears). The implementation only evaluates the samples inside each part's bounding
///   box grown by the exhaust radius and the margin, which cannot change the result: the result is
///   as if every sample were tested. Pure, deterministic.
/// \todo ISSUE 26-10-01-15 Thruster pods/flames pass through arms and guns
[[nodiscard]] std::optional<std::size_t> flameObstaclePart(std::span<BodyPart const> parts,
                                                           Vec3<double> const& center,
                                                           MilliMeterI32 radius,
                                                           Vec3<double> const& exhaust,
                                                           MilliMeterF64 length);

/// \brief As `flameObstaclePart(parts, center, radius, exhaust, length)`, with a part an
///   obstacle iff `isThrusterObstacle(part.kind, role, exhaust)`. So for a heel role no `k_foot`
///   index is ever returned, and for a main role along a forward-and-down exhaust no leg index
///   is; for a shoulder or waist role the two overloads return the same.
/// \pre as the role-less overload.
[[nodiscard]] std::optional<std::size_t> flameObstaclePart(std::span<BodyPart const> parts,
                                                           Vec3<double> const& center,
                                                           MilliMeterI32 radius,
                                                           Vec3<double> const& exhaust,
                                                           MilliMeterF64 length, ThrusterRole role);

/// \brief The direction a cell's table bit is evaluated along: the normalised jet direction
///   `g = (out, forward, up)` of `k_jet_directions` read as `(x, y, z)` that lies in the closure
///   of `cell`, if one does (at most one does), else `thrusterClearanceCellCenter(cell)`. Unit.
/// \pre `cell < k_thruster_clearance_cells`.
/// \detail `g` lies in the closure of cell `(f, i, j)` (face `f = 2 m + s`) iff its component on
///   axis `m` has the face's sign and the largest magnitude, ties included, and its other two
///   components divided by it lie in the closed intervals `[-1 + 2 i / N, -1 + 2 (i + 1) / N]`
///   and likewise for `j`. So a jet direction on a face edge or corner (a major-axis tie, 20 of
///   the 26) is the representative of every cell it touches: of its own cell
///   (`thrusterClearanceCell(g)`, ties to the earlier axis) and of the tied cells on the
///   neighbouring faces. A direction a few degrees off `g` that a non-identity bone frame sends
///   into a neighbouring face's cell therefore still reads `g`'s exact clearance.
[[nodiscard]] Vec3<double> thrusterClearanceCellRepresentative(std::size_t cell);

/// \brief The unit direction of jet direction `k` for an orb on `side`, in its bone's axes
///   `(x, y, z) = (right, forward, up)`: `normalized(σ out, forward, up)` of
///   `k_jet_directions[k]`, `σ = +1` for `k_right`, `-1` for `k_left`. \pre `k < 26`.
[[nodiscard]] Vec3<double> thrusterJetDirection(std::size_t k, ThrusterSide side);

/// \brief Whether exhaust `d` (bone axes, non-zero, any length) is forbidden for an orb of `role`
///   on `side` of `suit`. For `k_heel_outer` and `k_heel_inner`: with `σ = -1` on `k_left`, else
///   `+1`, `w = (σ d.x, d.y, d.z)` and `P = heelHullNearest(role, w)`
///   (modelling/suit/thruster_field.hpp), true iff `|P| < |w| cos(k_heel_fire_cone)`: the
///   direction lies more than `k_heel_fire_cone` from the role's hull (exactly at it is allowed;
///   a direction with no main component, `P = 0`, is forbidden). For every other role: true iff
///   the angle between `normalized(d)` and `thrusterJetDirection(k, side)` is strictly below
///   `k_thruster_forbidden_cone` for some bit `k` of `thrusterForbiddenMask(suit, role)`. Every
///   role: jet direction `k` is forbidden iff bit `k` of the mask is set. Mirror rule: `k_left`
///   with `d` equals `k_right` with `d`'s x negated. Scale-invariant.
/// \pre `d != 0`; `suit` valid; `role` one of `thrusterRoles(suit)`.
[[nodiscard]] bool thrusterForbidden(suit::SuitType suit, ThrusterRole role, ThrusterSide side,
                                     Vec3<double> const& d);

/// \brief Whether some direction of `cell` is allowed for an orb of `role` on `side` of `suit`:
///   true iff `thrusterForbidden(suit, role, side, d)` is false for at least one sample direction
///   `d` of the cell: its representative (`thrusterClearanceCellRepresentative`), its centre and
///   the 16 points of its boundary at quarters of each edge (the corners included), each the
///   face's major component `+-1` with the two others at `-1 + 2 (i + a) / N` and `-1 + 2 (j + b)
///   / N` for `a, b` in `{0, 1/4, 1/2, 3/4, 1}` with `a` or `b` at 0 or 1. Pure.
/// \pre `cell < k_thruster_clearance_cells`; `suit` valid; `role` one of `thrusterRoles(suit)`.
[[nodiscard]] bool thrusterCellOpen(suit::SuitType suit, ThrusterRole role, ThrusterSide side,
                                    std::size_t cell);

/// \brief Whether the exhaust of an orb at `center` (mm) with ball `radius`, along unit `exhaust`,
///   of length `length`, clears the solid `outside` (mm, negative inside): true iff every sample
///   `p_k` of `flameObstaclePart`'s rule (the same `a_k` and `p_k`, `f = k_pod_outlet_radius_share
///   r`) has `outside(p_k) >= f + k_thruster_clearance_margin_mm` (equality clears). Only the
///   samples inside the box `[low, high]` grown by `f + k_thruster_clearance_margin_mm` are
///   evaluated (and one step either side). Pure when `outside` is.
/// \pre `exhaust` unit; `length >= 0`; `low <= high`; `outside(p) >= f +
///   k_thruster_clearance_margin_mm` for every `p` outside that grown box (so skipping those
///   samples cannot change the result).
[[nodiscard]] bool exhaustClearsSolid(Vec3<double> const& center, MilliMeterI32 radius,
                                      Vec3<double> const& exhaust, MilliMeterF64 length,
                                      std::array<double, 3> const& low,
                                      std::array<double, 3> const& high,
                                      std::function<double(Vec3<double> const&)> const& outside);

}  // namespace unbound
