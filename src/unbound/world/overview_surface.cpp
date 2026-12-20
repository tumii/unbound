/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/overview_surface.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/world/layer_pair.hpp"
#include "src/unbound/world/plan_shape.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/top_surface.hpp"
#include "src/unbound/world/volume_sample.hpp"

namespace unbound {

bool isClosedGroundLayer(GameMap const& map, std::uint32_t g) {
    if (g + 1 >= map.layers.size() || g == upmostGroundLayer(map)) return false;
    return map.layers[g + 1].heights_m == map.layers[g].heights_m;
}

std::uint32_t foldedGroundLayer(GameMap const& map, std::uint32_t g) {
    while (isClosedGroundLayer(map, g)) g += 2;
    return g;
}

std::uint32_t defaultOverviewLayer(GameMap const& map) {
    return foldedGroundLayer(map, map.overview_layer.value_or(map.spawn_layer.value_or(0)));
}

namespace {

/// \brief Whether (x_mm, y_mm) lies in a footprint region of the bounded pair whose ceiling
///   layer is `ceiling`.
bool inBoundedPairFootprint(GameMap const& map, std::uint32_t ceiling, MilliMeterF64 x_mm,
                            MilliMeterF64 y_mm) {
    for (Region const& region : map.regions) {
        if (region.base_layer == ceiling && isBoundedPairFootprint(map, region) &&
            pointInRegionFootprint(map, region, toMillimetersF64(x_mm), toMillimetersF64(y_mm))) {
            return true;
        }
    }
    return false;
}

}  // namespace

MilliMeterF64 overviewSurfaceHeightOnLayer(GameMap const& map, std::uint32_t g, MilliMeterF64 x_mm,
                                           MilliMeterF64 y_mm) {
    if (g + 1 >= map.layers.size()) return topSurfaceHeight(map, x_mm, y_mm);
    if (boundedPairCeiling(map, g + 1) == std::optional<std::size_t>{g + 1} &&
        !inBoundedPairFootprint(map, g + 1, x_mm, y_mm)) {
        return topSurfaceHeight(map, x_mm, y_mm);
    }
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
