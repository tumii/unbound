/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>

#include "unbound/structure/structure_primitive.hpp"

namespace unbound {

/// \brief A plan-view point in world millimetres (map centre (0, 0)).
struct FootprintPoint {
    double x_mm = 0.0;
    double y_mm = 0.0;
    friend bool operator==(FootprintPoint const&, FootprintPoint const&) = default;
};

/// \brief The conservative top-down footprint of one structure: a convex quad plus its highest z.
struct StructureFootprint {
    std::array<FootprintPoint, 4>
        corners;  ///< local (+x,+y), (-x,+y), (-x,-y), (+x,-y) rotated by yaw
    double top_z_mm = 0.0;
    friend bool operator==(StructureFootprint const&, StructureFootprint const&) = default;
};

/// \brief Footprint of `s`. Pure.
/// \detail Box/wedge: half extents `half_x_mm` x `half_y_mm` about the centre, rotated by
///   `yaw_rad`, `top_z_mm = center_z_mm + half_z_mm`. A box's quad is the per-side max of its
///   bottom and top extents: a side with a negative top inset (an overhang) reaches out by
///   -inset, a side with a positive inset stays at the bottom extent; local min_x = -half_x +
///   min(0, top_inset_neg_x), max_x = half_x - min(0, top_inset_pos_x), likewise y. A tilted box
///   or wedge (structureTilted): the corners of structureCorners taken to world
///   (structureWorldPoint) and expressed in the yaw frame about the centre; the quad is the
///   yaw-rotated rectangle from their least to their greatest yaw-frame x and y (same corner
///   order), and `top_z_mm` is their greatest world z. The quad then contains the plan projection
///   of every point of the solid, and no point of the solid lies above `top_z_mm`. Arc: `R_out =
///   radius_mm + (arc_concave ? thickness_mm : 0)`, half extents `R_out` (local x) x `length_mm /
///   2` (local y), `top_z_mm = center_z_mm + R_out * max(-cos(theta))` over theta in
///   {sweep_start_rad, sweep_start_rad + sweep_rad, pi if pi lies within [sweep_start_rad,
///   sweep_start_rad + sweep_rad]} -- a full ring (sweep_rad >= 2 pi) therefore reaches `center_z +
///   R_out`; a sloped arc adds |slope| * length_mm / 2 (its highest end). A zero-extent primitive
///   yields four coincident corners (not an error). Corners are counter-clockwise when viewed
///   north-up. Frustum: the axis-aligned square of half extent max(radius_mm, top_radius_mm) about
///   the centre, `top_z_mm = center_z_mm + half_z_mm`. Sphere: the axis-aligned square of half
///   extent radius_mm, `top_z_mm = center_z_mm + radius_mm`. Yaw ignored for both (a conservative
///   quad, not the true disc); corners in the same order as the other kinds. Bend: with r_out =
///   radius_mm + (arc_concave ? thickness_mm : 0), the bounding rectangle, in the bend's yaw
///   frame (rotated by yaw_rad about the centre), of the plan-view annular sector at radii
///   [bend_radius_mm - r_out, bend_radius_mm + r_out] from the centre (a bowl: the disc sector of
///   radius r_out) over the revolution angles the tube occupies -- [0, bend_rad] counter-clockwise
///   from the yaw direction, or [pi, pi + bend_rad] for a bowl whose section lies on the -u side
///   (bendSectionSide, pipe_bend.hpp, -1); `top_z_mm = center_z_mm + r_out`.
///   Capsule: in the yaw frame (rotated by yaw_rad about the centre) the rectangle local x in
///   +-(half_z_mm * |sin(pitch_rad)| + radius_mm), local y in +-radius_mm, corners in the same
///   order as the other kinds; top_z_mm = center_z_mm + half_z_mm * |cos(pitch_rad)| + radius_mm.
///   The quad contains the plan projection of every point of the capsule, every side touches it,
///   and no point of it lies above top_z_mm, which its highest point reaches.
/// \pre A capsule (k_capsule) has `half_z_mm >= 0` (parseManifest and bakeMap guarantee it).
[[nodiscard]] StructureFootprint structureFootprint(StructurePrimitive const& s);

}  // namespace unbound
