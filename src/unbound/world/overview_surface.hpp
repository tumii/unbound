/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "src/unbound/world/map_data.hpp"
#include "unbound/common/units.hpp"

namespace unbound {

/// \brief The height the height-shade overview shows at world (x_mm, y_mm): the top of the map's
///   overview layer there, with everything from the ceiling above that layer cut away.
/// \detail g = map.overview_layer, or upmostGroundLayer(map) when absent.
///   - g + 1 >= layers.size() (g is the upmost layer): exactly topSurfaceHeight(map, x, y).
///   - Otherwise c = layerSurfaceAt(map, g + 1, x, y)'s height (the ceiling over layer g), and
///     the result is the upper bound of the highest interval of solidIntervals(map, x, y) whose
///     upper bound exists and lies at or below c. Solid regions and slabs that reach above c
///     are cut away with the rest.
///   - No such interval (the ceiling meets layer g's ground, so the column is one merged run up
///     to a higher top): layer g's own height, i.e. sampleGround's for g == 0 and
///     layerSurfaceAt(map, g, x, y)'s otherwise.
///   Structures are not part of it (as in topSurfaceHeight). Uses layer g + 1's raw samples
///   whatever its pair_bounded says (bakeMap refuses a map where that matters). Out-of-range
///   coordinates behave as in solidIntervals. Pure.
/// \pre map has at least one layer; buildRegionIndex has run since its regions changed; a set
///   overview_layer is even and below layers.size() (loadMap and bakeMap guarantee it;
///   undefined otherwise).
[[nodiscard]] MilliMeterF64 overviewSurfaceHeight(GameMap const& map, MilliMeterF64 x_mm,
                                                  MilliMeterF64 y_mm);

}  // namespace unbound
