/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>

#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/overview_terrain.hpp"

namespace unbound {

/// \brief Samples the overview surface of `map` (`overviewSurfaceHeight`) at the centre of each
///   of `cols` x `rows` equal cells covering the map's full horizontal extent (cell (c, r) centre
///   is `x = -width / 2 + (c + 0.5) * (width / cols)` in double, evaluated in exactly that order,
///   same for y with depth and rows) and normalises the heights to 0..255
///   against THIS map's sampled min/max.
/// \detail Each cell's byte is `floor(clamp((h - min) / range, 0, 1) * 255)` (clamped, then
///   truncated), where `h` is the cell's height, `min`/`max` the sampled extremes and
///   `range = max(1 mm, max - min)`. A map whose sampled heights span less than 1 mm (flat) yields
///   all zeros -- the range is floored at 1 mm, never divided by zero.
///   `map_width_mm`/`map_depth_mm` are `llround(map.width_m * 1000)` / depth likewise. Pure; cost
///   is `cols * rows` column queries, which is why callers build it ONCE per map, never per frame.
/// \pre cols >= 1 && rows >= 1; map.width_m > 0 && map.depth_m > 0 and map has at least one layer
///   (violations are undefined -- every real map satisfies this by bake).
[[nodiscard]] OverviewTerrain buildOverviewTerrain(GameMap const& map, std::uint32_t cols,
                                                   std::uint32_t rows);

/// \brief buildOverviewTerrain for an explicit ground layer `g`: samples
///   overviewSurfaceHeightOnLayer(map, g, ...) on the same cell centres and normalises against
///   this grid's own min/max with the same rule.
/// \detail buildOverviewTerrain(map, c, r) equals buildOverviewTerrainOnLayer(map,
///   defaultOverviewLayer(map), c, r) byte for byte. Cost cols * rows column queries: build once
///   per map.
/// \pre as buildOverviewTerrain, and g is even and g < map.layers.size().
[[nodiscard]] OverviewTerrain buildOverviewTerrainOnLayer(GameMap const& map, std::uint32_t g,
                                                          std::uint32_t cols, std::uint32_t rows);

}  // namespace unbound
