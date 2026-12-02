/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <optional>
#include <span>

#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/state/rubber_patch.hpp"

// The contact rule of rubber patches and their elastic response, shared by agent and round steps.
namespace unbound {

/// \brief Whether a body touching the environment with outward unit normal `n` touches a patch of
///   `patches` that is active at `now`.
/// \detail The body is the segment `axis_a`..`axis_b` swept by a sphere of `body_radius` (an
///   agent's upright capsule axis; a round passes its centre as both ends). Per patch with
///   `rubberPatchActive(patch, now)`: contact point `p` = (the segment's point closest to
///   `patch.center`) - `n * body_radius`; touched iff `|p - patch.center| <=
///   rubberPatchRadius(patch)` and `dot(n, patch.center - p) >= 0` (the face looks toward the
///   burst). True when any patch is touched; false for an empty span. Pure.
/// \pre `n` is a unit vector; `body_radius >= 0`; every patch's `source_weapon` has a
///   `weapon::Explosion`.
[[nodiscard]] bool touchesRubberPatch(std::span<RubberPatch const> patches, TickPoint now,
                                      Vec3<Length> const& axis_a, Vec3<Length> const& axis_b,
                                      Length body_radius, Vec3<double> const& n);

/// \brief The rubber response of velocity `v` against a face with outward unit normal `n`: the
///   mirror `v - 2 (v . n) n` when the into-face speed `-(v . n)` is at least
///   `k_rubber_min_bounce_speed`, nullopt otherwise (moving along or away, or slower).
/// \detail Keeps `|v|` and the tangential component exactly (before rounding). Pure.
/// \pre `n` is a unit vector.
[[nodiscard]] std::optional<Vec3<Speed>> rubberBounce(Vec3<Speed> const& v, Vec3<double> const& n);

}  // namespace unbound
