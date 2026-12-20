/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/overview_terrain.hpp"
#include "unbound/common/units.hpp"

namespace unbound {

/// \brief Height above the feet at which the minimap's viewer is placed among the levels.
inline constexpr double k_overview_level_probe_mm = 1000.0;
/// \brief Half-width of the band around a level boundary in which the held level is kept.
inline constexpr double k_overview_level_hysteresis_mm = 500.0;

/// \brief The ground layers that are levels of `map`, ascending: every ground layer that is not
///   closed (isClosedGroundLayer).
/// \detail A closed ground layer (its ceiling coincides with it at every sample, so it has no
///   open space anywhere) is not a level of its own; it folds into the next open ground layer
///   above it. The upmost ground layer is never closed, so the result is never empty and ends
///   with upmostGroundLayer(map). Level k is the k-th entry. Without closed layers level k is
///   ground layer 2k. Cost: up to every sample of every layer pair, so build it once per map
///   (OverviewLevels::layers) and pass that to the per-frame overloads below. Pure.
/// \pre map has at least one layer.
[[nodiscard]] std::vector<std::uint32_t> overviewLevelLayers(GameMap const& map);

/// \brief One overview grid per level of a map (overviewLevelLayers).
struct OverviewLevels {
    /// \brief layers[k] is level k's ground layer: overviewLevelLayers(map).
    std::vector<std::uint32_t> layers;
    /// \brief terrains[k] is buildOverviewTerrainOnLayer(map, layers[k], cols, rows).
    std::vector<OverviewTerrain> terrains;
    /// \brief The level the viewer-less overviews show: the k with layers[k] ==
    ///   defaultOverviewLayer(map).
    std::uint32_t default_level = 0;
    /// \brief terrains[level].
    /// \pre level < terrains.size() (undefined otherwise).
    [[nodiscard]] OverviewTerrain const& at(std::uint32_t level) const;
};

/// \brief Builds every level's grid of `map`, once per map.
/// \detail layers == overviewLevelLayers(map) and terrains.size() == layers.size() (1 for a one-
///   or two-layer map); terrains[default_level] equals buildOverviewTerrain(map, cols, rows) byte
///   for byte. Cost: terrains.size() * cols * rows column queries.
/// \pre as buildOverviewTerrain.
[[nodiscard]] OverviewLevels buildOverviewLevels(GameMap const& map, std::uint32_t cols,
                                                 std::uint32_t rows);

/// \brief The height between level k and level k + 1 at world (x_mm, y_mm): the middle of the
///   rock between level k's ceiling and level k + 1's ground.
/// \detail With a = overviewLevelLayers(map)[k] and b = overviewLevelLayers(map)[k + 1]:
///   (layerSurfaceAt(map, a + 1, x, y).height + layerSurfaceAt(map, b, x, y).height) / 2. Without
///   closed layers b == a + 2. Regions do not change it (a shaft through the slab keeps the
///   boundary of the layers it cuts). Since layers never cross, boundary(k) <= boundary(k + 1) at
///   every column. Pure.
/// \pre k + 1 < overviewLevelLayers(map).size() (undefined otherwise).
[[nodiscard]] MilliMeterF64 overviewLevelBoundary(GameMap const& map, std::uint32_t k,
                                                  MilliMeterF64 x_mm, MilliMeterF64 y_mm);

/// \brief overviewLevelBoundary with the level list given: level_layers stands for
///   overviewLevelLayers(map), which this overload does not compute.
/// \detail Two layer samples, no allocation. Equals overviewLevelBoundary(map, k, x, y) when
///   level_layers == overviewLevelLayers(map). Pure.
/// \pre k + 1 < level_layers.size(); level_layers are even indices below map.layers.size()
///   (undefined otherwise).
[[nodiscard]] MilliMeterF64 overviewLevelBoundary(GameMap const& map,
                                                  std::span<std::uint32_t const> level_layers,
                                                  std::uint32_t k, MilliMeterF64 x_mm,
                                                  MilliMeterF64 y_mm);

/// \brief The level a viewer with its feet at (x_mm, y_mm, z_mm) is on, for the minimap.
/// \detail probe = z_mm + k_overview_level_probe_mm; n = overviewLevelLayers(map).size().
///   - n == 1: 0, without sampling any layer.
///   - held empty or held >= n: the lowest k < n - 1 with probe < overviewLevelBoundary(k), else
///     n - 1. A probe exactly on a boundary is on the level above it.
///   - held h < n: h while (h == 0 or probe >= boundary(h - 1) - k_overview_level_hysteresis_mm)
///     and (h == n - 1 or probe < boundary(h) + k_overview_level_hysteresis_mm); otherwise as
///     with held empty.
///   A viewer under the lowest level's ground is on level 0. Computes overviewLevelLayers(map)
///   (see its cost); a per-frame caller uses the overload with the list built once. Pure.
/// \pre map has at least one layer; every layer height is finite.
[[nodiscard]] std::uint32_t overviewLevelAt(GameMap const& map, MilliMeterF64 x_mm,
                                            MilliMeterF64 y_mm, MilliMeterF64 z_mm,
                                            std::optional<std::uint32_t> held);

/// \brief overviewLevelAt with the level list given: level_layers stands for
///   overviewLevelLayers(map) (OverviewLevels::layers), which this overload does not compute.
/// \detail Same result as overviewLevelAt(map, x, y, z, held) when level_layers ==
///   overviewLevelLayers(map), with n = level_layers.size(). Samples at most 2 layers per
///   boundary it compares and allocates nothing, so it costs nothing measurable per frame. Pure.
/// \pre level_layers is non-empty, ascending, even indices below map.layers.size(); every layer
///   height is finite (undefined otherwise).
[[nodiscard]] std::uint32_t overviewLevelAt(GameMap const& map,
                                            std::span<std::uint32_t const> level_layers,
                                            MilliMeterF64 x_mm, MilliMeterF64 y_mm,
                                            MilliMeterF64 z_mm, std::optional<std::uint32_t> held);

}  // namespace unbound
