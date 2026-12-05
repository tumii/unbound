/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/floor_under.hpp"

namespace unbound {

std::optional<IntervalBound> floorUnder(GameMap const& map, MilliMeterF64 x_mm, MilliMeterF64 y_mm,
                                        MilliMeterF64 z_mm) {
    if (map.layers.empty()) return std::nullopt;
    double const z = z_mm.numerical_value_in(mm);
    std::optional<IntervalBound> floor;
    for (SolidInterval const& run : solidIntervals(map, x_mm, y_mm)) {
        bool const starts_at_or_below =
            !run.lower.has_value() || run.lower->height_mm.numerical_value_in(mm) <= z;
        if (!starts_at_or_below) break;
        if (!run.upper.has_value()) break;
        floor = run.upper;
    }
    return floor;
}

}  // namespace unbound
