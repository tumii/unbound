#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <optional>
#include <span>

#include "src/unbound/animation/thruster_clearance.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/thruster.hpp"

// The rest-pose check that a thruster orb's flame stays out of the suit, and the per-orb table of
// clear exhaust directions built from it, over the thruster table in //unbound/modelling:suit
// (`suitThrusters`, PLAN-thruster-orbs). Pure; never read by the simulation.
namespace unbound {

/// \brief The extra clearance (mm) a flame keeps from every obstacle (`flameObstaclePart`).
inline constexpr double k_thruster_clearance_margin_mm = 5.0;

/// \brief The direction every orb rests along when the suit does not jet, in its bone's axes
///   `(x, y, z) = (right, forward, up)`: down-back, `(0, -1/sqrt 2, -1/sqrt 2)`.
inline constexpr Vec3<double> k_thruster_idle_axis{0.0, -std::numbers::sqrt2 / 2.0,
                                                   -std::numbers::sqrt2 / 2.0};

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

/// \brief False for `k_upper_arm`, `k_elbow_joint`, `k_forearm`, `k_hand` (the arms are reworked
///   in steps 3 and 5 of the player-model redesign); true for every other kind, `k_backpack`
///   included.
[[nodiscard]] constexpr bool isThrusterObstacle(BodyPartKind kind) {
    return kind != BodyPartKind::k_upper_arm && kind != BodyPartKind::k_elbow_joint &&
           kind != BodyPartKind::k_forearm && kind != BodyPartKind::k_hand;
}

/// \brief The lowest index in `parts` of an obstacle (`isThrusterObstacle`) that the flame of an
///   orb at `center` (mm, same frame as `parts`) with ball `radius`, along unit `exhaust`, of
///   length `length`, comes too close to; `nullopt` when it clears every obstacle (an empty span
///   included).
/// \pre `exhaust` unit; `length >= 0`.
/// \detail Samples `a_k = min(10 k, length)` for `k = 0, 1, ...` up to and including `length`
///   (so `length == 0` samples only the outlet, `a_0 = 0`), points `p_k = center + exhaust *
///   (k_pod_outlet_depth_share * r + a_k)` (`r = radius`), flame radius `f_k =
///   thrusterFlameRadiusMm(radius, a_k, length)`; part `j` is too close iff
///   `bodyPartOutsideMm(parts[j], p_k) < f_k + k_thruster_clearance_margin_mm` for some `k`.
///   The implementation only
///   evaluates the samples inside each part's bounding box grown by the widest flame and the
///   margin, which cannot change the result: the result is as if every sample were tested. Pure,
///   deterministic.
[[nodiscard]] std::optional<std::size_t> flameObstaclePart(std::span<BodyPart const> parts,
                                                           Vec3<double> const& center,
                                                           MilliMeterI32 radius,
                                                           Vec3<double> const& exhaust,
                                                           MilliMeterF64 length);

/// \brief `!flameObstaclePart(suitBody(suit), c, r, exhaust, length).has_value()` for pod
///   `index` of `suitThrusters(suit)` (centre `c`, radius `r`), at rest: the flame clears the
///   drawn body (arm parts excluded, `isThrusterObstacle`) and the pack. Other orbs are not
///   obstacles here. \pre `suit` valid; `index < suitThrusters(suit).size()`; `exhaust` unit;
///   `length >= 0`.
[[nodiscard]] bool exhaustClearsBody(suit::SuitType suit, std::size_t index,
                                     Vec3<double> const& exhaust, MilliMeterF64 length);

/// \brief The clear-direction table of `suit` for flames of `length`: `pods =
///   suitThrusters(suit).size()`; bit `c` of `clear[i]` set iff `exhaustClearsBody(suit, i,
///   thrusterClearanceCellCenter(c), length)`; `nearest[i][c]` the clear cell `n` of pod `i`
///   with the largest `dot(centre(n), centre(c))`, `c` itself when
///   `c` is clear, `k_thruster_no_clear_cell` when pod `i` has no clear cell. Entries at or past
///   `pods` have no bit set and every `nearest` value `k_thruster_no_clear_cell`.
/// \pre `suit` valid; `length >= 0`.
/// \detail Cell centres only. Mirror symmetry of `clear`: for a mirror pair (entries `2q`, `2q +
///   1`), bit `c` of `clear[2q]` equals bit `c'` of `clear[2q + 1]` with `c' =
///   thrusterClearanceCell` of cell `c`'s centre with `x` negated, and `nearest` mirrors alike:
///   `nearest[2q][c]` is the mirror cell of `nearest[2q + 1][c']`. Ties in the dot (exact) go
///   first to the larger `sigma * centre(n).x` (`sigma` +1 for a right pod, -1 for a left one:
///   the outboard side), then to the lowest index of `n` for a right pod and of `n`'s mirror cell
///   for a left pod. Built once per suit at start-up (the 3D backend); deterministic.
[[nodiscard]] ThrusterClearance buildThrusterClearance(suit::SuitType suit, MilliMeterF64 length);

}  // namespace unbound
