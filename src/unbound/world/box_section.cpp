/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/box_section.hpp"

namespace unbound {

BoxSectionMm boxSectionAt(StructurePrimitive const& box, double local_z_mm) {
    double const t = (local_z_mm + box.half_z_mm) / (2.0 * box.half_z_mm);
    return {
        .min_x_mm = -box.half_x_mm + t * box.top_inset_neg_x_mm,
        .max_x_mm = box.half_x_mm - t * box.top_inset_pos_x_mm,
        .min_y_mm = -box.half_y_mm + t * box.top_inset_neg_y_mm,
        .max_y_mm = box.half_y_mm - t * box.top_inset_pos_y_mm,
    };
}

bool boxIsTapered(StructurePrimitive const& box) {
    return box.top_inset_neg_x_mm != 0.0 || box.top_inset_pos_x_mm != 0.0 ||
           box.top_inset_neg_y_mm != 0.0 || box.top_inset_pos_y_mm != 0.0;
}

bool boxShapeValid(StructurePrimitive const& box) {
    if (box.half_x_mm <= 0.0 || box.half_y_mm <= 0.0 || box.half_z_mm <= 0.0) return false;
    return 2.0 * box.half_x_mm - box.top_inset_neg_x_mm - box.top_inset_pos_x_mm > 0.0 &&
           2.0 * box.half_y_mm - box.top_inset_neg_y_mm - box.top_inset_pos_y_mm > 0.0;
}

}  // namespace unbound
