/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/overview_level.hpp"

#include "src/unbound/world/overview_surface.hpp"
#include "src/unbound/world/overview_terrain_build.hpp"
#include "src/unbound/world/volume_sample.hpp"

namespace unbound {

OverviewTerrain const& OverviewLevels::at(std::uint32_t level) const { return terrains[level]; }

std::vector<std::uint32_t> overviewLevelLayers(GameMap const& map) {
    std::vector<std::uint32_t> layers;
    std::uint32_t const upmost = upmostGroundLayer(map);
    for (std::uint32_t g = 0; g <= upmost; g += 2) {
        if (!isClosedGroundLayer(map, g)) layers.push_back(g);
    }
    return layers;
}

OverviewLevels buildOverviewLevels(GameMap const& map, std::uint32_t cols, std::uint32_t rows) {
    OverviewLevels levels;
    levels.layers = overviewLevelLayers(map);
    levels.terrains.reserve(levels.layers.size());
    std::uint32_t const default_layer = defaultOverviewLayer(map);
    for (std::uint32_t k = 0; k < levels.layers.size(); ++k) {
        levels.terrains.push_back(buildOverviewTerrainOnLayer(map, levels.layers[k], cols, rows));
        if (levels.layers[k] == default_layer) levels.default_level = k;
    }
    return levels;
}

namespace {

/// \brief overviewLevelBoundary between the levels on ground layers `lower` and `upper`.
MilliMeterF64 boundaryBetween(GameMap const& map, std::uint32_t lower, std::uint32_t upper,
                              MilliMeterF64 x_mm, MilliMeterF64 y_mm) {
    MilliMeterF64 const ceiling = layerSurfaceAt(map, lower + 1, x_mm, y_mm).height_mm;
    MilliMeterF64 const ground = layerSurfaceAt(map, upper, x_mm, y_mm).height_mm;
    return (ceiling + ground) / 2.0;
}

}  // namespace

MilliMeterF64 overviewLevelBoundary(GameMap const& map, std::span<std::uint32_t const> level_layers,
                                    std::uint32_t k, MilliMeterF64 x_mm, MilliMeterF64 y_mm) {
    return boundaryBetween(map, level_layers[k], level_layers[k + 1], x_mm, y_mm);
}

MilliMeterF64 overviewLevelBoundary(GameMap const& map, std::uint32_t k, MilliMeterF64 x_mm,
                                    MilliMeterF64 y_mm) {
    std::vector<std::uint32_t> const layers = overviewLevelLayers(map);
    return overviewLevelBoundary(map, layers, k, x_mm, y_mm);
}

std::uint32_t overviewLevelAt(GameMap const& map, std::span<std::uint32_t const> level_layers,
                              MilliMeterF64 x_mm, MilliMeterF64 y_mm, MilliMeterF64 z_mm,
                              std::optional<std::uint32_t> held) {
    auto const n = static_cast<std::uint32_t>(level_layers.size());
    if (n == 1) return 0;
    auto const boundary = [&](std::uint32_t k) {
        return boundaryBetween(map, level_layers[k], level_layers[k + 1], x_mm, y_mm);
    };
    MilliMeterF64 const probe = z_mm + milliMetersF64(k_overview_level_probe_mm);
    MilliMeterF64 const band = milliMetersF64(k_overview_level_hysteresis_mm);
    if (held && *held < n) {
        std::uint32_t const h = *held;
        bool const above_lower = h == 0 || probe >= boundary(h - 1) - band;
        bool const below_upper = h == n - 1 || probe < boundary(h) + band;
        if (above_lower && below_upper) return h;
    }
    for (std::uint32_t k = 0; k + 1 < n; ++k) {
        if (probe < boundary(k)) return k;
    }
    return n - 1;
}

std::uint32_t overviewLevelAt(GameMap const& map, MilliMeterF64 x_mm, MilliMeterF64 y_mm,
                              MilliMeterF64 z_mm, std::optional<std::uint32_t> held) {
    std::vector<std::uint32_t> const layers = overviewLevelLayers(map);
    return overviewLevelAt(map, layers, x_mm, y_mm, z_mm, held);
}

}  // namespace unbound
