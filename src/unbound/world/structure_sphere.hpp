/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {

/// \brief A structure's world-space bounding sphere, `radius` in mm about `center`.
struct BoundingSphere {
    Vec3<Length> center;
    Length radius;
};

/// \brief The bounding sphere of `s`: centred on the structure's centre, conservative (every point
///   of the solid, and every point for which `structureContainsPoint(s, p)` holds, lies inside it
///   or on it). Pure.
/// \detail Per kind, `reach` = radius about (center_x_mm, center_y_mm, center_z_mm):
///   box: sqrt(rx^2 + ry^2 + half_z^2) with rx = half_x + max(0, -top_inset_neg_x,
///   -top_inset_pos_x), ry likewise; wedge: sqrt(half_x^2 + half_y^2 + half_z^2) (box and wedge
///   whatever their yaw, pitch and roll); arc: sqrt(r_out^2 + length^2 / 4) with r_out = radius +
///   max(0, thickness) + |slope| * length / 2; frustum: sqrt(max(radius, top_radius)^2 +
///   half_z^2); sphere: radius; bend: sqrt(r_plan^2 + r_out^2) with r_out = radius + max(0,
///   thickness), r_plan = bend_radius + r_out;
///   capsule: half_z + radius.
/// \todo ISSUE 26-11-24-12 capsule sphere, footprint and bounds assume half_z_mm >= 0 without a
/// \pre
[[nodiscard]] BoundingSphere boundingSphere(StructurePrimitive const& s);

}  // namespace unbound
