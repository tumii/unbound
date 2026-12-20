/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/overview_terrain.hpp"
#include "unbound/common/units.hpp"

namespace unbound {

/// \brief Height above the feet at which the minimap's viewer is placed among the levels.
inline constexpr double k_overview_level_probe_mm = 1000.0;
/// \brief Half-width of the band around a level boundary in which the held level is kept.
inline constexpr double k_overview_level_hysteresis_mm = 500.0;

/// \brief One overview grid per level of a map. Level k is ground layer 2k.
struct OverviewLevels {
    /// \brief terrains[k] is buildOverviewTerrainOnLayer(map, 2k, cols, rows).
    std::vector<OverviewTerrain> terrains;
    /// \brief The level the viewer-less overviews show: defaultOverviewLayer(map) / 2.
    std::uint32_t default_level = 0;
    /// \brief terrains[level].
    /// \pre level < terrains.size() (undefined otherwise).
    [[nodiscard]] OverviewTerrain const& at(std::uint32_t level) const;
};

/// \brief Builds every level's grid of `map`, once per map.
/// \detail terrains.size() == upmostGroundLayer(map) / 2 + 1 (1 for a one- or two-layer map);
///   terrains[default_level] equals buildOverviewTerrain(map, cols, rows) byte for byte. Cost:
///   terrains.size() * cols * rows column queries.
/// \pre as buildOverviewTerrain.
[[nodiscard]] OverviewLevels buildOverviewLevels(GameMap const& map, std::uint32_t cols,
                                                 std::uint32_t rows);

/// \brief The height between level k and level k + 1 at world (x_mm, y_mm): the middle of the
///   slab between layer 2k + 1 (level k's ceiling) and layer 2k + 2 (level k + 1's ground).
/// \detail (layerSurfaceAt(map, 2k+1, x, y).height + layerSurfaceAt(map, 2k+2, x, y).height) / 2.
///   Regions do not change it (a shaft through the slab keeps the boundary of the layers it
///   cuts). Since layers never cross, boundary(k) <= boundary(k + 1) at every column. Pure.
/// \pre 2k + 2 < map.layers.size() (undefined otherwise).
[[nodiscard]] MilliMeterF64 overviewLevelBoundary(GameMap const& map, std::uint32_t k,
                                                  MilliMeterF64 x_mm, MilliMeterF64 y_mm);

/// \brief The level a viewer with its feet at (x_mm, y_mm, z_mm) is on, for the minimap.
/// \detail probe = z_mm + k_overview_level_probe_mm; n = upmostGroundLayer(map) / 2 + 1.
///   - n == 1: 0, without sampling any layer.
///   - held empty or held >= n: the lowest k < n - 1 with probe < overviewLevelBoundary(k), else
///     n - 1. A probe exactly on a boundary is on the level above it.
///   - held h < n: h while (h == 0 or probe >= boundary(h - 1) - k_overview_level_hysteresis_mm)
///     and (h == n - 1 or probe < boundary(h) + k_overview_level_hysteresis_mm); otherwise as
///     with held empty.
///   Samples at most 2 layers per boundary it compares. Pure.
/// \pre map has at least one layer; every layer height is finite.
[[nodiscard]] std::uint32_t overviewLevelAt(GameMap const& map, MilliMeterF64 x_mm,
                                            MilliMeterF64 y_mm, MilliMeterF64 z_mm,
                                            std::optional<std::uint32_t> held);

}  // namespace unbound
