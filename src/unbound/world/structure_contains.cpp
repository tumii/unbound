#include "src/unbound/world/structure_contains.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "src/unbound/world/box_section.hpp"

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

bool arcContains(StructurePrimitive const& s, LocalPoint const& p_sheared) {
    double const y_half = s.length_mm * 0.5;
    if (std::abs(p_sheared.y) > y_half) return false;
    LocalPoint const p{p_sheared.x, p_sheared.y, p_sheared.z - s.slope * p_sheared.y};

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
    for (double end : {s.sweep_start_rad, s.sweep_start_rad + s.sweep_rad}) {
        double const cx = r_mid * std::sin(end);
        double const cz = -r_mid * std::cos(end);
        double const dx = p.x - cx;
        double const dz = p.z - cz;
        if (std::sqrt(dx * dx + dz * dz) <= half_t) return true;
    }
    return false;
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

}  // namespace

bool structureContainsPoint(StructurePrimitive const& structure, Vec3<double> const& point_mm) {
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
            return false;
    }
    return false;
}

}  // namespace unbound
