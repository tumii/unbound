#include "src/unbound/world/structure_reflect.hpp"

#include <numbers>
#include <utility>

namespace unbound {

StructurePrimitive flipLocalY(StructurePrimitive s) {
    if (s.kind == StructureKind::k_box) std::swap(s.top_inset_neg_y_mm, s.top_inset_pos_y_mm);
    s.grid_offset_y_mm = -s.grid_offset_y_mm;
    return s;
}

StructurePrimitive reflectStructureX(StructurePrimitive s) {
    s.center_x_mm = -s.center_x_mm;
    s.yaw_rad = std::numbers::pi - s.yaw_rad;
    return flipLocalY(s);
}

StructurePrimitive reflectStructureY(StructurePrimitive s) {
    s.center_y_mm = -s.center_y_mm;
    s.yaw_rad = -s.yaw_rad;
    return flipLocalY(s);
}

}  // namespace unbound
