/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <span>

#include "unbound/common/vec3.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {

/// \brief Whether `s` takes the tilted path: `s.kind` is k_box or k_wedge and `pitch_rad != 0` or
///   `roll_rad != 0`.
/// \detail An arc, bend, frustum, sphere or capsule is never tilted, whatever its pitch_rad and
///   roll_rad hold (a capsule's pitch is read by structureAxes and its own rules, not by the box
///   and wedge path). -0.0 counts as 0. Pure.
[[nodiscard]] bool structureTilted(StructurePrimitive const& s);

/// \brief A structure's local x, y and z axes as world unit vectors: the columns of its
///   local-to-world rotation.
struct StructureAxes {
    Vec3<double> x;
    Vec3<double> y;
    Vec3<double> z;
};

/// \brief The local axes of `s` in world coordinates.
/// \detail Box and wedge: R = Rz(yaw_rad) * Ry(pitch_rad) * Rx(roll_rad). With cy, sy = cos, sin
///   of yaw_rad, cp, sp of pitch_rad and cr, sr of roll_rad:
///   x = (cy*cp, sy*cp, -sp),
///   y = (cy*sp*sr - sy*cr, sy*sp*sr + cy*cr, cp*sr),
///   z = (cy*sp*cr + sy*sr, sy*sp*cr - cy*sr, cp*cr).
///   So a positive pitch gives x a negative z (the local +x end lowers), a positive roll gives y a
///   positive z. Capsule: the same with roll = 0 whatever roll_rad holds:
///   x = (cy*cp, sy*cp, -sp), y = (-sy, cy, 0), z = (cy*sp, sy*sp, cp); z is the capsule's axis.
///   Every other kind: the same with pitch = roll = 0, that is x = (cy, sy, 0),
///   y = (-sy, cy, 0), z = (0, 0, 1), whatever its pitch_rad and roll_rad hold. The axes are
///   orthonormal and right-handed (cross(x, y) = z) for any finite angles. Pure.
[[nodiscard]] StructureAxes structureAxes(StructurePrimitive const& s);

/// \brief `world_mm` in the local frame of `s`: (dot(d, x), dot(d, y), dot(d, z)) with
///   d = world_mm - (center_x_mm, center_y_mm, center_z_mm) and x, y, z = structureAxes(s). The
///   centre maps to (0, 0, 0). Pure.
[[nodiscard]] Vec3<double> structureLocalPoint(StructurePrimitive const& s,
                                               Vec3<double> const& world_mm);

/// \brief `local_mm` (in the local frame of `s`) in world: centre + x * local.x + y * local.y +
///   z * local.z with x, y, z = structureAxes(s). The inverse of structureLocalPoint: a round
///   trip returns its input to rounding. Pure.
[[nodiscard]] Vec3<double> structureWorldPoint(StructurePrimitive const& s,
                                               Vec3<double> const& local_mm);

/// \brief The corners of a box or wedge in its local frame (mm); the first `count` of `points`
///   are valid.
struct StructureCorners {
    std::array<Vec3<double>, 8> points{};
    std::size_t count = 0;
};

/// \brief The vertices of `s`'s convex solid in its local frame.
/// \detail With hx, hy, hz the half extents. Box (count 8): the bottom face at z = -hz:
///   (-hx, -hy), (hx, -hy), (hx, hy), (-hx, hy); then the top face at z = +hz:
///   (-hx + top_inset_neg_x_mm, -hy + top_inset_neg_y_mm), (hx - top_inset_pos_x_mm,
///   -hy + top_inset_neg_y_mm), (hx - top_inset_pos_x_mm, hy - top_inset_pos_y_mm),
///   (-hx + top_inset_neg_x_mm, hy - top_inset_pos_y_mm) (a plain box: insets 0). Wedge
///   (count 6): the same four bottom corners, then (hx, -hy, hz), (hx, hy, hz). The solid is the
///   convex hull of these points, and every one lies on its surface. Arc, bend, frustum, sphere,
///   capsule: count 0. Ignores pitch, roll and yaw (local frame). Pure.
[[nodiscard]] StructureCorners structureCorners(StructurePrimitive const& s);

/// \brief One face of a box or wedge: four indices into `structureCorners(s).points`,
///   counter-clockwise seen from outside, so `cross(p1 - p0, p2 - p0)` points out of the solid. A
///   triangle has -1 as its fourth index.
using StructureFace = std::array<int, 4>;

/// \brief The faces of a box: bottom, top, -y, +x, +y, -x.
inline constexpr std::array<StructureFace, 6> k_box_faces{
    {{0, 3, 2, 1}, {4, 5, 6, 7}, {0, 1, 5, 4}, {1, 2, 6, 5}, {2, 3, 7, 6}, {3, 0, 4, 7}}};

/// \brief The faces of a wedge: bottom, +x back, slope, -y (triangle), +y (triangle).
inline constexpr std::array<StructureFace, 5> k_wedge_faces{
    {{0, 3, 2, 1}, {1, 2, 5, 4}, {0, 4, 5, 3}, {0, 1, 4, -1}, {2, 3, 5, -1}}};

/// \brief The faces of a `kind` solid over `structureCorners`: `k_box_faces` for k_box,
///   `k_wedge_faces` for k_wedge, empty for any other kind. Pure.
[[nodiscard]] constexpr std::span<StructureFace const> structureFaces(StructureKind kind) {
    if (kind == StructureKind::k_box) return k_box_faces;
    if (kind == StructureKind::k_wedge) return k_wedge_faces;
    return {};
}

}  // namespace unbound
