/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <optional>
#include <span>

#include "src/unbound/physics/solid_set.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {

/// \brief How close a body comes to a solid, in mm, before firstHit calls it a touch.
inline constexpr double k_first_hit_tolerance_mm = 1e-4;

/// \brief An upright body moving in a straight line without turning: a point (both sizes 0), a
///   sphere (axis_mm 0) or an upright capsule.
struct MovingBody {
    Vec3<double> bottom_mm;  ///< The lower end of its axis at t = 0, in world mm.
    Vec3<double> motion_mm;  ///< Its displacement from t = 0 to t = 1.
    double radius_mm = 0.0;
    double axis_mm = 0.0;  ///< The axis's length, upward from bottom_mm.
};

/// \brief Where a moving body first touches a solid.
struct FirstHit {
    double t = 0.0;         ///< In [0, 1]: the body's axis bottom is bottom_mm + t * motion_mm.
    Vec3<double> normal;    ///< Unit, out of the solid toward the body.
    Vec3<double> point_mm;  ///< The contact on the solid's surface.
};

/// \brief The first touch of `body` with `solid` at a t in [0, t_max], or nullopt.
/// \pre every field finite; radius_mm >= 0, axis_mm >= 0; 0 <= t_max <= 1; `solid` meets
///   capsuleStructureOverlap's preconditions.
/// \detail The body touches at t when its distance from the solid is at most
///   k_first_hit_tolerance_mm (capsuleStructureOverlap with radius_mm +
///   k_first_hit_tolerance_mm). That test is true at the returned pose, and a hit at t > 0 overlaps
///   by no more than the tolerance: it is the first touch, or follows it while the body closes in
///   by less than k_first_hit_tolerance_mm. Only after a start pose the overlap test wrongly
///   reports clear (ISSUE 26-12-22-32) can a hit at t > 0 lie deeper. Nothing is sampled: a solid
///   of any thickness on the path is found, at any speed. A path that only grazes the solid counts
///   as touching; one whose nearest approach is a gap within k_first_hit_tolerance_mm may count
///   either way. A body that touches or overlaps at t = 0, as capsuleStructureOverlap judges it,
///   gives t = 0, with that overlap's normal and point. A zero motion tests the start pose alone.
///   For a sloped arc the distance is capsuleArcOverlap's, in the vertical plane of the
///   cross-section. Pure; safe on several threads at once.
[[nodiscard]] std::optional<FirstHit> firstHit(StructurePrimitive const& solid,
                                               MovingBody const& body, double t_max = 1.0);

/// \brief A first hit and the solid it is with.
struct SolidHit {
    std::size_t solid_index = 0;
    FirstHit hit;
};

/// \brief The earliest firstHit of `body` over the solids of `solids` whose index is not in
///   `skipped`; the lower index on equal t; nullopt when there is none.
/// \pre firstHit's, for every solid.
/// \detail The same with and without a structure grid. Pure; safe on several threads at once.
[[nodiscard]] std::optional<SolidHit> firstSolidHit(SolidSet const& solids, MovingBody const& body,
                                                    std::span<std::size_t const> skipped = {});

}  // namespace unbound
