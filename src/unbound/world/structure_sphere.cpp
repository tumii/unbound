/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/structure_sphere.hpp"

#include <algorithm>
#include <cmath>

namespace unbound {

BoundingSphere boundingSphere(StructurePrimitive const& s) {
    Vec3<Length> const center{s.center_x_mm * mm, s.center_y_mm * mm, s.center_z_mm * mm};
    double reach = 0.0;
    switch (s.kind) {
        case StructureKind::k_box: {
            double const reach_x =
                s.half_x_mm + std::max({0.0, -s.top_inset_neg_x_mm, -s.top_inset_pos_x_mm});
            double const reach_y =
                s.half_y_mm + std::max({0.0, -s.top_inset_neg_y_mm, -s.top_inset_pos_y_mm});
            reach = std::sqrt(reach_x * reach_x + reach_y * reach_y + s.half_z_mm * s.half_z_mm);
            break;
        }
        case StructureKind::k_wedge:
            reach = std::sqrt(s.half_x_mm * s.half_x_mm + s.half_y_mm * s.half_y_mm +
                              s.half_z_mm * s.half_z_mm);
            break;
        case StructureKind::k_arc: {
            // Every arc point is within the outer shell radius of the axis, the
            // axis within half its length of the center (and, sloped, within
            // |slope| * length / 2 of the centre's height). The wall extends the
            // thickness outward past radius_mm for a concave ride.
            double const r_out =
                s.radius_mm + std::max(0.0, s.thickness_mm) + std::abs(s.slope) * s.length_mm * 0.5;
            reach = std::sqrt(r_out * r_out + 0.25 * s.length_mm * s.length_mm);
            break;
        }
        case StructureKind::k_frustum: {
            double const r_max = std::max(s.radius_mm, s.top_radius_mm);
            reach = std::sqrt(r_max * r_max + s.half_z_mm * s.half_z_mm);
            break;
        }
        case StructureKind::k_sphere:
            reach = s.radius_mm;
            break;
        case StructureKind::k_bend: {
            double const r_out = s.radius_mm + std::max(0.0, s.thickness_mm);
            double const r_plan = s.bend_radius_mm + r_out;
            reach = std::sqrt(r_plan * r_plan + r_out * r_out);
            break;
        }
        case StructureKind::k_capsule:
            reach = s.half_z_mm + s.radius_mm;
            break;
    }
    return {center, reach * mm};
}

}  // namespace unbound
