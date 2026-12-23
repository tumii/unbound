/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

/// \file
/// \brief Predicates and searches over a map's structures that tests share.
#pragma once

#include <cmath>
#include <cstddef>
#include <numbers>
#include <optional>

#include "src/unbound/world/map_data.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound::testing {

/// \brief Whether `s` is a plain box: kind `k_box`, `pitch_rad` and `roll_rad` 0, all four top
///   insets 0, and `half_x_mm`, `half_y_mm`, `half_z_mm` all > 0, so its top face is flat at
///   `center_z_mm + half_z_mm` over its whole yawed footprint.
[[nodiscard]] inline bool isPlainBox(StructurePrimitive const& s) {
    return s.kind == StructureKind::k_box && s.pitch_rad == 0.0 && s.roll_rad == 0.0 &&
           s.top_inset_neg_x_mm == 0.0 && s.top_inset_pos_x_mm == 0.0 &&
           s.top_inset_neg_y_mm == 0.0 && s.top_inset_pos_y_mm == 0.0 && s.half_x_mm > 0.0 &&
           s.half_y_mm > 0.0 && s.half_z_mm > 0.0;
}

/// \brief The index of the plain box (isPlainBox) of `map.structures` with the greatest top
///   (`center_z_mm + half_z_mm`), the lowest index on a tie; `std::nullopt` when the map has none.
[[nodiscard]] inline std::optional<std::size_t> highestPlainBox(GameMap const& map) {
    std::optional<std::size_t> best;
    for (std::size_t i = 0; i < map.structures.size(); ++i) {
        StructurePrimitive const& s = map.structures[i];
        if (isPlainBox(s) &&
            (!best || s.center_z_mm + s.half_z_mm >
                          map.structures[*best].center_z_mm + map.structures[*best].half_z_mm)) {
            best = i;
        }
    }
    return best;
}

/// \brief A tall 2 m square block whose upright corner lies at `corner_mm` and points along `out`.
/// \detail A plain box (isPlainBox) with half extents 1000, 1000 and 20,000 mm, centred at
///   `corner_mm`'s height.
/// \pre `out` is a horizontal unit vector.
[[nodiscard]] inline StructurePrimitive cornerPointing(Vec3<double> const& corner_mm,
                                                       Vec3<double> const& out) {
    constexpr double k_half_mm = 1000.0;
    Vec3<double> const centre = corner_mm - out * (k_half_mm * std::numbers::sqrt2);
    StructurePrimitive block;
    block.kind = StructureKind::k_box;
    block.center_x_mm = centre.x;
    block.center_y_mm = centre.y;
    block.center_z_mm = centre.z;
    block.half_x_mm = k_half_mm;
    block.half_y_mm = k_half_mm;
    block.half_z_mm = 20'000.0;
    block.yaw_rad = std::atan2(out.y, out.x) + std::numbers::pi / 4.0;
    return block;
}

}  // namespace unbound::testing
