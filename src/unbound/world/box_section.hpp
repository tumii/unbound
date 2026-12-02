/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "unbound/structure/structure_primitive.hpp"

namespace unbound {

/// \brief A box's horizontal cross-section at one local height, in its yaw-local frame (mm).
struct BoxSectionMm {
    double min_x_mm = 0.0;
    double max_x_mm = 0.0;
    double min_y_mm = 0.0;
    double max_y_mm = 0.0;
};

/// \brief The local cross-section of `box` at local height `local_z_mm`.
/// \detail With t = (local_z_mm + half_z_mm) / (2 * half_z_mm): min_x = -half_x + t *
///   top_inset_neg_x, max_x = half_x - t * top_inset_pos_x, min_y = -half_y + t * top_inset_neg_y,
///   max_y = half_y - t * top_inset_pos_y. Linear in local_z; outside [-half_z, half_z] it
///   extrapolates (callers clamp). All insets 0 -> (-half_x, half_x, -half_y, half_y) at every
///   height. Reads only the half extents and the four top insets. Pure.
/// \pre `box.half_z_mm > 0`.
[[nodiscard]] BoxSectionMm boxSectionAt(StructurePrimitive const& box, double local_z_mm);

/// \brief Whether any of `box`'s four top insets is non-zero. Pure.
[[nodiscard]] bool boxIsTapered(StructurePrimitive const& box);

/// \brief Whether `box`'s top extents are positive: `2 * half_x_mm - top_inset_neg_x_mm -
///   top_inset_pos_x_mm > 0` and the same in y, and every half extent (x, y, z) > 0. The bake
///   refuses a box that fails this. Pure.
[[nodiscard]] bool boxShapeValid(StructurePrimitive const& box);

}  // namespace unbound
