/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/overview_level.hpp"

#include "src/unbound/world/overview_surface.hpp"
#include "src/unbound/world/overview_terrain_build.hpp"
#include "src/unbound/world/volume_sample.hpp"

namespace unbound {

OverviewTerrain const& OverviewLevels::at(std::uint32_t level) const { return terrains[level]; }

OverviewLevels buildOverviewLevels(GameMap const& map, std::uint32_t cols, std::uint32_t rows) {
    OverviewLevels levels;
    std::uint32_t const count = upmostGroundLayer(map) / 2 + 1;
    levels.terrains.reserve(count);
    for (std::uint32_t k = 0; k < count; ++k) {
        levels.terrains.push_back(buildOverviewTerrainOnLayer(map, 2 * k, cols, rows));
    }
    levels.default_level = defaultOverviewLayer(map) / 2;
    return levels;
}

MilliMeterF64 overviewLevelBoundary(GameMap const& map, std::uint32_t k, MilliMeterF64 x_mm,
                                    MilliMeterF64 y_mm) {
    MilliMeterF64 const ceiling = layerSurfaceAt(map, 2 * k + 1, x_mm, y_mm).height_mm;
    MilliMeterF64 const ground = layerSurfaceAt(map, 2 * k + 2, x_mm, y_mm).height_mm;
    return (ceiling + ground) / 2.0;
}

std::uint32_t overviewLevelAt(GameMap const& map, MilliMeterF64 x_mm, MilliMeterF64 y_mm,
                              MilliMeterF64 z_mm, std::optional<std::uint32_t> held) {
    std::uint32_t const n = upmostGroundLayer(map) / 2 + 1;
    if (n == 1) return 0;
    MilliMeterF64 const probe = z_mm + milliMetersF64(k_overview_level_probe_mm);
    MilliMeterF64 const band = milliMetersF64(k_overview_level_hysteresis_mm);
    if (held && *held < n) {
        std::uint32_t const h = *held;
        bool const above_lower =
            h == 0 || probe >= overviewLevelBoundary(map, h - 1, x_mm, y_mm) - band;
        bool const below_upper =
            h == n - 1 || probe < overviewLevelBoundary(map, h, x_mm, y_mm) + band;
        if (above_lower && below_upper) return h;
    }
    for (std::uint32_t k = 0; k + 1 < n; ++k) {
        if (probe < overviewLevelBoundary(map, k, x_mm, y_mm)) return k;
    }
    return n - 1;
}

}  // namespace unbound
