/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/structure_reflect.hpp"

#include <numbers>
#include <utility>

namespace unbound {

StructurePrimitive flipLocalY(StructurePrimitive s) {
    switch (s.kind) {
        case StructureKind::k_box:
            std::swap(s.top_inset_neg_y_mm, s.top_inset_pos_y_mm);
            s.grid_offset_y_mm = -s.grid_offset_y_mm;
            break;
        case StructureKind::k_arc:
            s.slope = -s.slope;
            s.grid_offset_y_mm = -s.grid_offset_y_mm;
            std::swap(s.start_joined, s.end_joined);
            break;
        case StructureKind::k_bend:
            if (s.bend_radius_mm > 0.0) {
                s.yaw_rad -= s.bend_rad;
                s.grid_offset_y_mm = -(s.bend_radius_mm * s.bend_rad + s.grid_offset_y_mm);
            } else {
                s.yaw_rad += std::numbers::pi - s.bend_rad;
                s.sweep_start_rad = -(s.sweep_start_rad + s.sweep_rad);
                s.grid_offset_y_mm = -s.grid_offset_y_mm;
            }
            std::swap(s.start_joined, s.end_joined);
            break;
        case StructureKind::k_wedge:
        case StructureKind::k_frustum:
        case StructureKind::k_sphere:
        case StructureKind::k_capsule:
            s.grid_offset_y_mm = -s.grid_offset_y_mm;
            break;
    }
    return s;
}

StructurePrimitive reflectStructureX(StructurePrimitive s) {
    s.center_x_mm = -s.center_x_mm;
    s.yaw_rad = std::numbers::pi - s.yaw_rad;
    s.roll_rad = -s.roll_rad;
    return flipLocalY(s);
}

StructurePrimitive reflectStructureY(StructurePrimitive s) {
    s.center_y_mm = -s.center_y_mm;
    s.yaw_rad = -s.yaw_rad;
    s.roll_rad = -s.roll_rad;
    return flipLocalY(s);
}

}  // namespace unbound
