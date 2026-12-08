/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/structure_contains.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

#include "src/unbound/world/box_section.hpp"
#include "src/unbound/world/pipe_bend.hpp"
#include "src/unbound/world/structure_frame.hpp"

namespace unbound {

namespace {

struct LocalPoint {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};

LocalPoint toLocal(StructurePrimitive const& s, Vec3<double> const& point_mm) {
    double const dx = point_mm.x - s.center_x_mm;
    double const dy = point_mm.y - s.center_y_mm;
    double const cos_yaw = std::cos(s.yaw_rad);
    double const sin_yaw = std::sin(s.yaw_rad);
    return {cos_yaw * dx + sin_yaw * dy, -sin_yaw * dx + cos_yaw * dy, point_mm.z - s.center_z_mm};
}

/// \brief Whether `point_mm` is outside the untapered box `s` by a margin no rounding of
///   `toLocal` can bridge: its z beyond the half height, or its horizontal distance from the
///   centre beyond the box's half diagonal with a relative and an absolute slack. Needs no trig.
bool boxClearlyOutside(StructurePrimitive const& s, Vec3<double> const& point_mm) {
    if (std::abs(point_mm.z - s.center_z_mm) > s.half_z_mm) return true;
    double const dx = point_mm.x - s.center_x_mm;
    double const dy = point_mm.y - s.center_y_mm;
    double const half_diagonal_sq = s.half_x_mm * s.half_x_mm + s.half_y_mm * s.half_y_mm;
    return dx * dx + dy * dy > half_diagonal_sq * (1.0 + 1e-6) + 1.0;
}

bool boxContains(StructurePrimitive const& s, LocalPoint const& p) {
    if (!boxIsTapered(s)) {
        return std::abs(p.x) <= s.half_x_mm && std::abs(p.y) <= s.half_y_mm &&
               std::abs(p.z) <= s.half_z_mm;
    }
    if (std::abs(p.z) > s.half_z_mm) return false;
    BoxSectionMm const section = boxSectionAt(s, p.z);
    return p.x >= section.min_x_mm && p.x <= section.max_x_mm && p.y >= section.min_y_mm &&
           p.y <= section.max_y_mm;
}

bool wedgeContains(StructurePrimitive const& s, LocalPoint const& p) {
    if (std::abs(p.x) > s.half_x_mm || std::abs(p.y) > s.half_y_mm) return false;
    if (p.z < -s.half_z_mm) return false;
    if (s.half_x_mm <= 0.0) return p.z <= s.half_z_mm;
    double const ramp_z = p.x * s.half_z_mm / s.half_x_mm;
    return p.z <= ramp_z;
}

// Sweep angle of a local (x, z) radial point, 0 at local -z (straight down),
// increasing toward local +x -- the same convention arc fields are authored
// against (StructurePrimitive::sweep_start_rad's doc comment).
double arcAngleOf(double x, double z) {
    double phi = std::atan2(x, -z);
    if (phi < 0.0) phi += 2.0 * std::numbers::pi;
    return phi;
}

bool angleInSweep(double phi, double start, double sweep) {
    if (sweep >= 2.0 * std::numbers::pi - 1e-9) return true;
    double d = std::fmod(phi - start, 2.0 * std::numbers::pi);
    if (d < 0.0) d += 2.0 * std::numbers::pi;
    return d <= sweep;
}

/// \brief Whether in-plane point (x, z), relative to the pipe axis, lies inside the cross-section
///   `s` reads from its arc fields (surface inclusive), a rounded lip counted only at a sweep end
///   that is faced (`start_faced`, `end_faced`).
bool sectionContains(StructurePrimitive const& s, double x, double z, bool start_faced,
                     bool end_faced) {
    LocalPoint const p{x, 0.0, z};
    double const thickness = std::max(0.0, s.thickness_mm);
    double const r_lo = s.arc_concave ? s.radius_mm : std::max(0.0, s.radius_mm - thickness);
    double const r_hi = s.arc_concave ? s.radius_mm + thickness : s.radius_mm;
    double const rho = std::sqrt(p.x * p.x + p.z * p.z);

    bool const closed = s.sweep_rad >= 2.0 * std::numbers::pi - 1e-9;
    if (rho >= r_lo && rho <= r_hi &&
        (closed || angleInSweep(arcAngleOf(p.x, p.z), s.sweep_start_rad, s.sweep_rad))) {
        return true;
    }

    if (closed || s.arc_edge != ArcEdge::k_rounded) return false;
    double const half_t = 0.5 * (r_hi - r_lo);
    if (half_t < 1e-6) return false;
    double const r_mid = 0.5 * (r_lo + r_hi);
    for (auto const& [end, faced] : {std::pair{s.sweep_start_rad, start_faced},
                                     std::pair{s.sweep_start_rad + s.sweep_rad, end_faced}}) {
        if (!faced) continue;
        double const cx = r_mid * std::sin(end);
        double const cz = -r_mid * std::cos(end);
        double const dx = p.x - cx;
        double const dz = p.z - cz;
        if (std::sqrt(dx * dx + dz * dz) <= half_t) return true;
    }
    return false;
}

/// \brief Arc containment in its yaw-local frame: within the extrusion and, after the shear is
///   undone (z - slope * y), inside the cross-section.
bool arcContains(StructurePrimitive const& s, LocalPoint const& p) {
    if (std::abs(p.y) > s.length_mm * 0.5) return false;
    return sectionContains(s, p.x, p.z - s.slope * p.y, true, true);
}

/// \brief Bend containment: the point's meridian half-plane must carry the cross-section, and its
///   in-plane coordinates lie inside it (a bowl's on-axis sweep end has no lip).
bool bendContains(StructurePrimitive const& s, Vec3<double> const& point_mm) {
    BendMeridian const m = bendMeridianAt(s, point_mm.x, point_mm.y);
    if (!m.in_range) return false;
    return sectionContains(s, m.s_mm, point_mm.z - s.center_z_mm,
                           bendSweepEndFaced(s, s.sweep_start_rad),
                           bendSweepEndFaced(s, s.sweep_start_rad + s.sweep_rad));
}

/// \brief Frustum containment in world axes (yaw ignored): within the height span and no farther
///   from the axis than the radius interpolated linearly from bottom to top at that height.
bool frustumContains(StructurePrimitive const& s, Vec3<double> const& point_mm) {
    double const dz = point_mm.z - s.center_z_mm;
    if (std::abs(dz) > s.half_z_mm) return false;
    double const dx = point_mm.x - s.center_x_mm;
    double const dy = point_mm.y - s.center_y_mm;
    double const t = (dz + s.half_z_mm) / (2.0 * s.half_z_mm);
    double const radius_at_z = s.radius_mm + (s.top_radius_mm - s.radius_mm) * t;
    return dx * dx + dy * dy <= radius_at_z * radius_at_z;
}

/// \brief Sphere containment in world axes: the squared distance to the centre at most R^2.
bool sphereContains(StructurePrimitive const& s, Vec3<double> const& point_mm) {
    double const dx = point_mm.x - s.center_x_mm;
    double const dy = point_mm.y - s.center_y_mm;
    double const dz = point_mm.z - s.center_z_mm;
    return dx * dx + dy * dy + dz * dz <= s.radius_mm * s.radius_mm;
}

/// \brief Whether `point_mm` lies within radius_mm of the capsule's axis segment (world frame).
/// \detail The projection onto the axis a = structureAxes(s).z is clamped to [-half_z, half_z].
/// \pre `s.half_z_mm >= 0` (as boundingSphere, structureFootprint and structureBounds require).
bool capsuleContains(StructurePrimitive const& s, Vec3<double> const& point_mm) {
    Vec3<double> const a = structureAxes(s).z;
    double const dx = point_mm.x - s.center_x_mm;
    double const dy = point_mm.y - s.center_y_mm;
    double const dz = point_mm.z - s.center_z_mm;
    double const half = std::abs(s.half_z_mm);
    double const t = std::clamp(dx * a.x + dy * a.y + dz * a.z, -half, half);
    double const ex = dx - t * a.x;
    double const ey = dy - t * a.y;
    double const ez = dz - t * a.z;
    return ex * ex + ey * ey + ez * ez <= s.radius_mm * s.radius_mm;
}

}  // namespace

bool structureContainsPoint(StructurePrimitive const& structure, Vec3<double> const& point_mm) {
    if (structureTilted(structure)) {
        Vec3<double> const l = structureLocalPoint(structure, point_mm);
        LocalPoint const p{l.x, l.y, l.z};
        return structure.kind == StructureKind::k_box ? boxContains(structure, p)
                                                      : wedgeContains(structure, p);
    }
    if (structure.kind == StructureKind::k_box && !boxIsTapered(structure) &&
        boxClearlyOutside(structure, point_mm)) {
        return false;
    }
    LocalPoint const p = toLocal(structure, point_mm);
    switch (structure.kind) {
        case StructureKind::k_box:
            return boxContains(structure, p);
        case StructureKind::k_wedge:
            return wedgeContains(structure, p);
        case StructureKind::k_arc:
            return arcContains(structure, p);
        case StructureKind::k_frustum:
            return frustumContains(structure, point_mm);
        case StructureKind::k_sphere:
            return sphereContains(structure, point_mm);
        case StructureKind::k_bend:
            return bendContains(structure, point_mm);
        case StructureKind::k_capsule:
            return capsuleContains(structure, point_mm);
    }
    return false;
}

}  // namespace unbound
