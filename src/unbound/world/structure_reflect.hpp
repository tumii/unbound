#pragma once

#include "src/unbound/world/structure_primitive.hpp"

namespace unbound {

/// \brief `s` with its local y axis reversed in place (centre and yaw unchanged): the shape
///   mirrored across its own local x-z plane.
/// \detail k_box: swaps top_inset_neg_y_mm and top_inset_pos_y_mm. Every other kind is already
///   symmetric across its local x-z plane in shape. Every kind also negates grid_offset_y_mm (the
///   render-only grid phase follows the flipped local y); nothing else changes. Pure.
[[nodiscard]] StructurePrimitive flipLocalY(StructurePrimitive s);

/// \brief `s` reflected across the world plane x = 0.
/// \detail centre_x negated, yaw -> pi - yaw, then flipLocalY (a world reflection is a rotation
///   plus a local-y flip). So for every point p: structureContainsPoint(reflectStructureX(s),
///   (-p.x, p.y, p.z)) == structureContainsPoint(s, p). Pure.
[[nodiscard]] StructurePrimitive reflectStructureX(StructurePrimitive s);

/// \brief `s` reflected across the world plane y = 0: centre_y negated, yaw -> -yaw, then
///   flipLocalY; the same containment relation with (p.x, -p.y, p.z). Pure.
[[nodiscard]] StructurePrimitive reflectStructureY(StructurePrimitive s);

}  // namespace unbound
