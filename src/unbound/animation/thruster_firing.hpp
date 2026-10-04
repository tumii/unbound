#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>

#include "src/unbound/animation/thruster_clearance.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/thruster.hpp"

// Where each of a suit's thruster pods points and whether it fires for a wanted exhaust, the
// rest-pose check that a pod's flame stays out of the suit, and the per-pod table of clear exhaust
// directions built from it: the drawn-only rule over the thruster table in
// //unbound/modelling:suit (`suitThrusters`, PLAN-thruster-pods, PLAN-plate-redesign-second-pass).
// Pure; never read by the simulation.
namespace unbound {

/// \brief A shin pod's exhaust leans back from straight down by at least this angle
///   (engineering: the flame clears the heel).
inline constexpr DegreeI32 k_boot_shin_back_tilt = 20 * deg;
/// \brief The extra clearance (mm) a flame keeps from every obstacle in `exhaustClearsBody`.
inline constexpr double k_thruster_clearance_margin_mm = 5.0;
/// \brief The widest angle between the wanted exhaust and the closest clear direction at which a
///   pod still fires (developer 2026-10-02, widened from 45 degrees the same day: the drawn suit
///   tilts with the thrust, and the wanted exhaust is mapped into the posed bone every frame, so a
///   pod that starts further off swings into line).
inline constexpr DegreeI32 k_thruster_fire_cone = 60 * deg;

/// \brief The radius (mm) of the flame of a pod of ball radius `pod_radius`, drawn as a cone of
///   length `length` (mm) from its outlet, at `along` (mm) past the outlet: `f * pod_radius * (1 -
///   along / length)` with `f = k_pod_outlet_radius_share` (modelling/suit/thruster.hpp), clamped
///   to `[0, f * pod_radius]`; `f * pod_radius` for every `along` when `length <= 0`. So the flame
///   is widest at the outlet, exactly as wide as the pod's cut-out floor, and narrows linearly to
///   its apex. Pure.
[[nodiscard]] inline double thrusterFlameRadiusMm(MilliMeterI32 pod_radius, double along,
                                                  double length) {
    double const outlet =
        k_pod_outlet_radius_share * static_cast<double>(pod_radius.numerical_value_in(mm));
    if (length <= 0.0) return outlet;
    return outlet * std::clamp(1.0 - (along / length), 0.0, 1.0);
}

/// \brief Where a pod points and whether it fires. `exhaust` is unit, in the carrying bone's
///   axes `(x, y, z) = (right, forward, up)` (as `boneDirection`).
struct ThrusterAim {
    Vec3<double> exhaust;
    bool fires;
};

namespace detail {

/// \brief `angle` in radians.
[[nodiscard]] inline double thrusterAngleRad(DegreeI32 angle) {
    return static_cast<double>(angle.numerical_value_in(deg)) * std::numbers::pi / 180.0;
}

/// \brief `+1` for `k_right`, `-1` for `k_left`.
[[nodiscard]] constexpr double thrusterSideSign(ThrusterSide side) {
    return side == ThrusterSide::k_left ? -1.0 : 1.0;
}

/// \brief How far (mm) `p` (body frame, `(right, forward, up)`) lies outside `part`'s solid;
///   negative inside. The box is axis-aligned about `a`; with `taper_bottom_half_right > 0` its
///   `right` half width at `p`'s height is the linear taper from `taper_bottom_half_right` at the
///   bottom face to `half_extents.right` at the top face, clamped to that range.
[[nodiscard]] inline double thrusterOutsideOf(BodyPart const& part, Vec3<double> const& p) {
    auto const mm_of = [](MilliMeterI32 v) {
        return static_cast<double>(v.numerical_value_in(mm));
    };
    auto const point_of = [&](FrameOffsetMm const& o) {
        return Vec3<double>{mm_of(o.right), mm_of(o.forward), mm_of(o.up)};
    };
    Vec3<double> const a = point_of(part.a);
    double const radius = mm_of(part.radius);
    switch (part.shape) {
        case BodyPartShape::k_sphere:
            return magnitude(p - a) - radius;
        case BodyPartShape::k_capsule:
        case BodyPartShape::k_cylinder: {
            Vec3<double> const segment = point_of(part.b) - a;
            double const length_sq = dot(segment, segment);
            double const along = length_sq > 0.0 ? dot(p - a, segment) / length_sq : 0.0;
            if (part.shape == BodyPartShape::k_capsule) {
                return magnitude(p - (a + (segment * std::clamp(along, 0.0, 1.0)))) - radius;
            }
            double const length = std::sqrt(length_sq);
            double const radial = magnitude(p - (a + (segment * along)));
            return std::max({radial - radius, -along * length, (along - 1.0) * length});
        }
        case BodyPartShape::k_box: {
            Vec3<double> const half = point_of(part.half_extents);
            Vec3<double> const d = p - a;
            double half_width = half.x;
            double const bottom = mm_of(part.taper_bottom_half_right);
            if (bottom > 0.0) {
                double const above = std::clamp((d.z + half.z) / (2.0 * half.z), 0.0, 1.0);
                half_width = bottom + ((half.x - bottom) * above);
            }
            return std::max(
                {std::fabs(d.x) - half_width, std::fabs(d.y) - half.y, std::fabs(d.z) - half.z});
        }
    }
    return 0.0;
}

/// \brief The step (mm) between `exhaustClearsBody`'s sample points.
inline constexpr double k_exhaust_sample_step_mm = 10.0;

}  // namespace detail

/// \brief The direction a pod of `role` on `side` points while it does not fire, in its bone's
///   axes, with `σ = -1` for `k_left` and `+1` for `k_right`: `k_main` and `k_boot_ankle`
///   `(0, 0, -1)`; `k_shoulder` and `k_shoulder_flank` `(σ, 0, 0)`; `k_shoulder_top`
///   `(0, 0, 1)`; `k_boot_shin` `(0, -sin γ, -cos γ)` with `γ = k_boot_shin_back_tilt`. Unit.
///   `thrusterAim` returns it for a pod that does not fire; it is the housing axis of an embedded
///   pod and points away from a holder pod's yoke base (thruster_housing.hpp).
[[nodiscard]] inline Vec3<double> thrusterIdleAxis(ThrusterRole role, ThrusterSide side) {
    double const sigma = detail::thrusterSideSign(side);
    switch (role) {
        case ThrusterRole::k_main:
        case ThrusterRole::k_boot_ankle:
            return {0.0, 0.0, -1.0};
        case ThrusterRole::k_shoulder:
        case ThrusterRole::k_shoulder_flank:
            return {sigma, 0.0, 0.0};
        case ThrusterRole::k_shoulder_top:
            return {0.0, 0.0, 1.0};
        case ThrusterRole::k_boot_shin: {
            double const gamma = detail::thrusterAngleRad(k_boot_shin_back_tilt);
            return {0.0, -std::sin(gamma), -std::cos(gamma)};
        }
    }
    return {0.0, 0.0, -1.0};
}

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

/// \brief Whether pod `index` of `suitThrusters(suit)`, exhausting along `exhaust` (body frame,
///   rest pose), fires without its flame of length `length` meeting the suit or a housing
///   (PLAN-thruster-housings).
/// \pre `suit` valid; `index < suitThrusters(suit).size()`; `exhaust` unit; `length >= 0`.
/// \detail With `c`, `r` the pod's centre and radius, `n = thrusterIdleAxis(role, side)` (at rest
///   the bone's axes are the body frame's), first the pod's own housing (thruster_housing.hpp):
///   - `thrusterHousingKind(role) == k_embedded`: false when the angle between `exhaust` and `n`
///     exceeds `atan(k_pod_outlet_depth_share / k_pod_outlet_radius_share)` (about 42.5 degrees:
///     the outlet disc's rim would dip behind the lip plane);
///   - `k_holder`, `a = (0, 1, 0)`: false when the angle between `exhaust` and `a` or `-a` is
///     below `atan(k_pod_outlet_radius_share / k_pod_outlet_depth_share) + asin(k_yoke_boss_share
///     / k_yoke_reach_share)` (about 65 degrees: the bosses), or the angle to `-n` is below
///     `k_yoke_base_half_angle + asin(k_pod_outlet_radius_share / k_housing_recess_share)` (the
///     base).
///   Otherwise samples `a_k = min(10 k, length)` mm for `k = 0, 1, ...` up to and including `a_k =
///   length`, points `p_k = c + exhaust * (k_pod_outlet_depth_share * r + a_k)`, flame radius
///   `f_k = thrusterFlameRadiusMm(r, a_k, length)`, `m = k_thruster_clearance_margin_mm`; false
///   iff some `p_k` lies too close to an obstacle:
///   - a part of `suitBody(suit)` that is the pod's mount (`thrusterOutsideOf(part, c) < r`: the
///     pod's ball touches its primitive, e.g. the pack under a main, the shin behind a boot pod):
///     `thrusterOutsideOf(part, p_k) < m` (the flame's axis only: a flame may brush its own
///     mount's armour);
///   - any other part: `thrusterOutsideOf(part, p_k) < g(part) + f_k + m`, with `A =
///     armorLayout(suit)`, `g = armorReach(A, kind)` for `k_neck`, `k_upper_arm`, `k_forearm`,
///     `k_thigh`, `k_shin`, `k_shoulder_joint`; `4 * scale_thickness` for `k_chest` and
///     `k_abdomen` when `A.scale_mail` (their plates are on the front, away from every pod), else
///     0; 0 for every other kind;
///   - another pod's ball (centre `c'`, radius `r'`): `|p_k - c'| < r' + f_k + m`;
///   - a housing: `thrusterHousingDistance(suit, p_k, nullopt) < m` (the flame's axis only: a
///     flame may brush a housing's edge with its width, but never starts inside one or has its
///     axis inside one).
///   The test is sampled: a graze shorter than the 10 mm step between samples may pass. An
///   implementation may stop sampling once every remaining sample provably clears (e.g. the
///   point has left the bounding box of all grown obstacles, housings included, and moves away
///   from it); the result is as if every sample were tested. Pure, deterministic.
[[nodiscard]] bool exhaustClearsBody(suit::SuitType suit, std::size_t index,
                                     Vec3<double> const& exhaust, MilliMeterF64 length);

/// \brief The clear-direction table of `suit` for flames of `length`: `pods =
///   suitThrusters(suit).size()`; bit `c` of `clear[i]` set iff `exhaustClearsBody(suit, i,
///   thrusterClearanceCellCenter(c), length)`; `nearest[i][c]` the clear cell `n` of pod `i`
///   with the largest `dot(centre(n), centre(c))`, `c` itself when
///   `c` is clear, `k_thruster_no_clear_cell` when pod `i` has no clear cell. Entries at or past
///   `pods` have no bit set and every `nearest` value `k_thruster_no_clear_cell`.
/// \pre `suit` valid; `length >= 0`.
/// \detail Cell centres only (D7: a flame may brush an edge inside a clear cell). Mirror symmetry
///   of `clear`: for a mirror pair (entries `2q`, `2q + 1`), bit `c` of `clear[2q]` equals bit
///   `c'` of `clear[2q + 1]` with `c' = thrusterClearanceCell` of cell `c`'s centre with `x`
///   negated, and `nearest` mirrors alike: `nearest[2q][c]` is the mirror cell of
///   `nearest[2q + 1][c']`. Ties in the dot (exact) go first to the larger `sigma *
///   centre(n).x` (`sigma` +1 for a right pod, -1 for a left one: the outboard side), then to the
///   lowest index of `n` for a right pod and of `n`'s mirror cell for a left pod. Built once per
///   suit at start-up
///   (the 3D backend); deterministic.
[[nodiscard]] ThrusterClearance buildThrusterClearance(suit::SuitType suit, MilliMeterF64 length);

/// \brief The aim of pod `index` of `suit` for the wanted exhaust `wanted` (bone axes).
/// \pre `clearance` is `buildThrusterClearance(suit, ...)`; `index < clearance.pods`; `wanted`
///   unit (a non-unit, non-zero `wanted` is returned unchanged in case 1 and normalised for the
///   cone test; zero is unspecified).
/// \detail With `c = thrusterClearanceCell(wanted)`, `n = clearance.nearest[index][c]`, `idle =
///   thrusterIdleAxis(role, side)` (role, side of `suitThrusters(suit)[index]`):
///   1. bit `c` of `clearance.clear[index]` set: `{wanted, true}` (exactly along the wanted
///      exhaust);
///   2. else, `n != k_thruster_no_clear_cell` and `dot(thrusterClearanceCellCenter(n),
///      unit(wanted)) >= cos(k_thruster_fire_cone)`: `{thrusterClearanceCellCenter(n), true}`
///      (the closest clear direction, which still contributes to the force);
///   3. else `{idle, false}`.
///   "Closest" is measured from the centre of `wanted`'s cell, so case 2 may pick a clear cell
///   up to half a cell farther from `wanted` itself. A firing aim's exhaust is always within
///   `k_thruster_fire_cone` of `wanted` and in a clear cell. Pure.
[[nodiscard]] ThrusterAim thrusterAim(ThrusterClearance const& clearance, suit::SuitType suit,
                                      std::size_t index, Vec3<double> const& wanted);

}  // namespace unbound
