/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>

#include "src/unbound/world/map_data.hpp"
#include "unbound/common/units.hpp"

namespace unbound {

/// \brief Whether ground layer `g` is closed: the ceiling layer g + 1 exists and coincides with
///   it at every sample, so there is no open space over layer g anywhere.
/// \detail True exactly when g < upmostGroundLayer(map) and layer g + 1's heights_m equal layer
///   g's sample for sample (same count, every value equal). The upmost ground layer is never
///   closed, also when a lone ceiling above it coincides with it. A closed ground layer is not a
///   level of its own: it folds into the next open ground layer above it (foldedGroundLayer).
///   Compares samples until the first difference. Pure.
/// \pre g is even and g < map.layers.size() (undefined otherwise).
[[nodiscard]] bool isClosedGroundLayer(GameMap const& map, std::uint32_t g);

/// \brief The lowest ground layer at or above `g` that is not closed (isClosedGroundLayer).
/// \detail g itself when it is open; the upmost ground layer at the latest. Pure.
/// \pre g is even and g < map.layers.size() (undefined otherwise).
[[nodiscard]] std::uint32_t foldedGroundLayer(GameMap const& map, std::uint32_t g);

/// \brief The ground layer the viewer-less overviews shade: foldedGroundLayer of
///   map.overview_layer when set, else of map.spawn_layer when set, else of 0.
/// \detail A baked map always has overview_layer set (bakeMap falls back to the folded spawn
///   layer), so the later fallbacks serve hand-built maps only. A set overview_layer that is
///   closed folds upward as well. Pure.
/// \pre a set overview_layer or spawn_layer is even and below map.layers.size() (loadMap and
///   bakeMap guarantee it).
[[nodiscard]] std::uint32_t defaultOverviewLayer(GameMap const& map);

/// \brief overviewSurfaceHeight for an explicit ground layer `g` instead of the map's default
///   overview layer: the top of layer g at world (x_mm, y_mm), with everything from the ceiling
///   above it (layer g + 1) cut away.
/// \detail Same rules as overviewSurfaceHeight with g given (g is used as given, not folded);
///   overviewSurfaceHeight(map, x, y) ==
///   overviewSurfaceHeightOnLayer(map, defaultOverviewLayer(map), x, y) for every x, y. Pure.
/// \pre map has at least one layer; buildRegionIndex has run since its regions changed; g is even
///   and g < map.layers.size() (undefined otherwise).
[[nodiscard]] MilliMeterF64 overviewSurfaceHeightOnLayer(GameMap const& map, std::uint32_t g,
                                                         MilliMeterF64 x_mm, MilliMeterF64 y_mm);

/// \brief The height the height-shade overview shows at world (x_mm, y_mm): the top of the map's
///   overview layer there, with everything from the ceiling above that layer cut away.
/// \detail g = defaultOverviewLayer(map).
///   - g + 1 >= layers.size() (g is the upmost layer): exactly topSurfaceHeight(map, x, y).
///   - Otherwise c = layerSurfaceAt(map, g + 1, x, y)'s height (the ceiling over layer g), and
///     the result is the upper bound of the highest interval of solidIntervals(map, x, y) whose
///     upper bound exists and lies at or below c. Solid regions and slabs that reach above c
///     are cut away with the rest.
///   - No such interval (the ceiling meets layer g's ground, so the column is one merged run up
///     to a higher top): layer g's own height, i.e. sampleGround's for g == 0 and
///     layerSurfaceAt(map, g, x, y)'s otherwise.
///   Structures are not part of it (as in topSurfaceHeight). Uses layer g + 1's raw samples
///   whatever its pair_bounded says, except that where layer g + 1 is the ceiling of a bounded
///   pair (boundedPairCeiling) and (x, y) lies in none of that pair's footprint regions
///   (isBoundedPairFootprint, pointInRegionFootprint), the result is topSurfaceHeight(map, x, y):
///   there the pair does not exist and nothing caps layer g. Out-of-range
///   coordinates behave as in solidIntervals. Pure.
/// \pre map has at least one layer; buildRegionIndex has run since its regions changed; a set
///   overview_layer or spawn_layer is even and below layers.size() (loadMap and bakeMap
///   guarantee it; undefined otherwise).
[[nodiscard]] MilliMeterF64 overviewSurfaceHeight(GameMap const& map, MilliMeterF64 x_mm,
                                                  MilliMeterF64 y_mm);

}  // namespace unbound
