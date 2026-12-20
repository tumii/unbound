/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/overview_surface.hpp"

#include <cstdint>
#include <vector>

#include "src/unbound/world/top_surface.hpp"
#include "src/unbound/world/volume_sample.hpp"

namespace unbound {

std::uint32_t defaultOverviewLayer(GameMap const& map) {
    return map.overview_layer.value_or(map.spawn_layer.value_or(0));
}

MilliMeterF64 overviewSurfaceHeightOnLayer(GameMap const& map, std::uint32_t g, MilliMeterF64 x_mm,
                                           MilliMeterF64 y_mm) {
    if (g + 1 >= map.layers.size()) return topSurfaceHeight(map, x_mm, y_mm);
    MilliMeterF64 const cut_mm = layerSurfaceAt(map, g + 1, x_mm, y_mm).height_mm;
    std::vector<SolidInterval> const intervals = solidIntervals(map, x_mm, y_mm);
    for (auto it = intervals.rbegin(); it != intervals.rend(); ++it) {
        if (it->upper && it->upper->height_mm <= cut_mm) return it->upper->height_mm;
    }
    if (g == 0) return sampleGround(map, x_mm, y_mm).height_mm;
    return layerSurfaceAt(map, g, x_mm, y_mm).height_mm;
}

MilliMeterF64 overviewSurfaceHeight(GameMap const& map, MilliMeterF64 x_mm, MilliMeterF64 y_mm) {
    return overviewSurfaceHeightOnLayer(map, defaultOverviewLayer(map), x_mm, y_mm);
}

}  // namespace unbound
