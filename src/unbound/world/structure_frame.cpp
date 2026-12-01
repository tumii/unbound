/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/structure_frame.hpp"

#include <cmath>

namespace unbound {

namespace {

/// \brief Whether `s` is a kind that reads pitch_rad and roll_rad (box or wedge).
bool takesTilt(StructurePrimitive const& s) {
    return s.kind == StructureKind::k_box || s.kind == StructureKind::k_wedge;
}

/// \brief Whether `s` is a kind that reads pitch_rad (box, wedge or capsule).
bool takesPitch(StructurePrimitive const& s) {
    return takesTilt(s) || s.kind == StructureKind::k_capsule;
}

}  // namespace

bool structureTilted(StructurePrimitive const& s) {
    if (!takesTilt(s)) return false;
    return s.pitch_rad != 0.0 || s.roll_rad != 0.0;
}

StructureAxes structureAxes(StructurePrimitive const& s) {
    double const pitch = takesPitch(s) ? s.pitch_rad : 0.0;
    double const roll = takesTilt(s) ? s.roll_rad : 0.0;
    double const cy = std::cos(s.yaw_rad);
    double const sy = std::sin(s.yaw_rad);
    double const cp = std::cos(pitch);
    double const sp = std::sin(pitch);
    double const cr = std::cos(roll);
    double const sr = std::sin(roll);
    return {.x = Vec3<double>{cy * cp, sy * cp, -sp},
            .y = Vec3<double>{cy * sp * sr - sy * cr, sy * sp * sr + cy * cr, cp * sr},
            .z = Vec3<double>{cy * sp * cr + sy * sr, sy * sp * cr - cy * sr, cp * cr}};
}

Vec3<double> structureLocalPoint(StructurePrimitive const& s, Vec3<double> const& world_mm) {
    StructureAxes const a = structureAxes(s);
    double const dx = world_mm.x - s.center_x_mm;
    double const dy = world_mm.y - s.center_y_mm;
    double const dz = world_mm.z - s.center_z_mm;
    return Vec3<double>{a.x.x * dx + a.x.y * dy + a.x.z * dz, a.y.x * dx + a.y.y * dy + a.y.z * dz,
                        a.z.x * dx + a.z.y * dy + a.z.z * dz};
}

Vec3<double> structureWorldPoint(StructurePrimitive const& s, Vec3<double> const& local_mm) {
    StructureAxes const a = structureAxes(s);
    return Vec3<double>{
        s.center_x_mm + a.x.x * local_mm.x + a.y.x * local_mm.y + a.z.x * local_mm.z,
        s.center_y_mm + a.x.y * local_mm.x + a.y.y * local_mm.y + a.z.y * local_mm.z,
        s.center_z_mm + a.x.z * local_mm.x + a.y.z * local_mm.y + a.z.z * local_mm.z};
}

StructureCorners structureCorners(StructurePrimitive const& s) {
    StructureCorners c;
    if (!takesTilt(s)) return c;
    double const hx = s.half_x_mm;
    double const hy = s.half_y_mm;
    double const hz = s.half_z_mm;
    c.points[0] = Vec3<double>{-hx, -hy, -hz};
    c.points[1] = Vec3<double>{hx, -hy, -hz};
    c.points[2] = Vec3<double>{hx, hy, -hz};
    c.points[3] = Vec3<double>{-hx, hy, -hz};
    if (s.kind == StructureKind::k_wedge) {
        c.points[4] = Vec3<double>{hx, -hy, hz};
        c.points[5] = Vec3<double>{hx, hy, hz};
        c.count = 6;
        return c;
    }
    double const lo_x = -hx + s.top_inset_neg_x_mm;
    double const hi_x = hx - s.top_inset_pos_x_mm;
    double const lo_y = -hy + s.top_inset_neg_y_mm;
    double const hi_y = hy - s.top_inset_pos_y_mm;
    c.points[4] = Vec3<double>{lo_x, lo_y, hz};
    c.points[5] = Vec3<double>{hi_x, lo_y, hz};
    c.points[6] = Vec3<double>{hi_x, hi_y, hz};
    c.points[7] = Vec3<double>{lo_x, hi_y, hz};
    c.count = 8;
    return c;
}

}  // namespace unbound
