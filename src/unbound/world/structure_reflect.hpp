/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "unbound/structure/structure_primitive.hpp"

namespace unbound {

/// \brief `s` with its local y axis reversed in place: the shape mirrored across its own local
///   x-z plane. The centre never moves; yaw_rad is unchanged for every kind but k_bend, whose
///   revolution range is re-expressed by a yaw turn (see below).
/// \detail k_box: swaps top_inset_neg_y_mm and top_inset_pos_y_mm. k_arc: negates slope and
///   swaps start_joined with end_joined (its ends trade places). k_bend with bend_radius_mm > 0:
///   yaw_rad -= bend_rad (the mirrored revolution range [-bend_rad, 0] restarted at its new phi =
///   0), grid_offset_y_mm = -(bend_radius_mm * bend_rad + grid_offset_y_mm), joined flags
///   swapped. k_bend with bend_radius_mm == 0 (a bowl): the cross-section moves to the other side
///   of the axis, sweep_start_rad = -(sweep_start_rad + sweep_rad) (the cross-section angles
///   mirrored), yaw_rad += pi - bend_rad, grid_offset_y_mm negated, joined flags swapped -- the
///   same solid as the corner rule would give, chosen so the bowl's render grid stays the mirror
///   image of the original's. Wedge, frustum, sphere and capsule are symmetric across their local
///   x-z plane in shape. Every kind other than the corner bend negates grid_offset_y_mm (the
///   render-only grid phase follows the flipped local y); nothing else changes. pitch_rad and
///   roll_rad are unchanged (mirroring a box, wedge or capsule across its own local x-z plane keeps
///   its frame). Pure.
[[nodiscard]] StructurePrimitive flipLocalY(StructurePrimitive s);

/// \brief `s` reflected across the world plane x = 0.
/// \detail centre_x negated, yaw -> pi - yaw, roll_rad negated (every kind; pitch_rad
///   unchanged), then flipLocalY (a world reflection is a rotation plus a local-y flip). So for
///   every point p: structureContainsPoint(reflectStructureX(s),
///   (-p.x, p.y, p.z)) == structureContainsPoint(s, p). Pure.
[[nodiscard]] StructurePrimitive reflectStructureX(StructurePrimitive s);

/// \brief `s` reflected across the world plane y = 0: centre_y negated, yaw -> -yaw, roll_rad
///   negated (pitch_rad unchanged), then flipLocalY; the same containment relation with (p.x, -p.y,
///   p.z). Pure.
[[nodiscard]] StructurePrimitive reflectStructureY(StructurePrimitive s);

}  // namespace unbound
