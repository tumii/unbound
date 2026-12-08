/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "unbound/common/vec3.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {

/// \brief How far every face of `structureBounds` lies outside the structure's own extent.
inline constexpr double k_structure_bounds_slack_mm = 1.0;

/// \brief An axis-aligned world box in mm, faces inclusive.
struct StructureBounds {
    Vec3<double> min_mm;
    Vec3<double> max_mm;
};

/// \brief A conservative axis-aligned box around `s`: every point for which
///   `structureContainsPoint(s, point)` holds lies inside it, faces inclusive.
/// \pre as `structureContainsPoint` (a tapered box has `half_z_mm > 0`), and a capsule
///   (k_capsule) has `half_z_mm >= 0` (parseManifest and bakeMap guarantee it).
/// \detail x and y: the min and max over the corners of `structureFootprint(s)`. z, with
///   `R_out = radius_mm + (arc_concave ? thickness_mm : 0)`: box and wedge `center_z_mm ±
///   half_z_mm`, a tilted one (structureTilted) from the least to the greatest world z of its
///   corners (structureWorldPoint of structureCorners); arc `center_z_mm ± (R_out + |slope| *
///   length_mm / 2)`, whatever the sweep; frustum `center_z_mm ± half_z_mm`; sphere `center_z_mm ±
///   radius_mm`; bend `center_z_mm ± R_out`; capsule
///   `center_z_mm ± (half_z_mm * |cos(pitch_rad)| + radius_mm)`. Every min is then lowered and
///   every max raised by `k_structure_bounds_slack_mm`, so `min_mm <= max_mm` on each axis, also
///   for a zero-extent primitive. Yaw rotates only the plan corners. Pure.
[[nodiscard]] StructureBounds structureBounds(StructurePrimitive const& s);

}  // namespace unbound
