/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/top_surface.hpp"

#include <vector>

#include "src/unbound/world/volume_sample.hpp"

namespace unbound {

MilliMeterF64 topSurfaceHeight(GameMap const& map, MilliMeterF64 x_mm, MilliMeterF64 y_mm) {
    std::vector<SolidInterval> const intervals = solidIntervals(map, x_mm, y_mm);
    for (auto it = intervals.rbegin(); it != intervals.rend(); ++it) {
        if (it->upper) return it->upper->height_mm;
    }
    return sampleGround(map, x_mm, y_mm).height_mm;
}

}  // namespace unbound
