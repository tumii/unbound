/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "src/unbound/world/map_data.hpp"
#include "unbound/common/units.hpp"

namespace unbound {

/// \brief The height of the highest terrain surface in the column at world (`x_mm`, `y_mm`): what
///   a view from straight above sees of the solid world there.
/// \detail The upper bound of the highest interval of `solidIntervals(map, x_mm, y_mm)` that has
///   an upper bound. So: over plain ground, layer 0's height (bit for bit `sampleGround`'s in a
///   column with one layer and no region); over a slab, the slab's top; in a shaft through the
///   slab, the surface under the shaft; under a ceiling with rock to +infinity above it, the
///   highest surface below that rock; over a solid region, the region's top where that is the
///   highest solid; for a bounded pair, the pair's top inside a footprint and whatever lies under
///   it outside. Structures are not part of it. A column whose intervals all lack an upper bound
///   gives `sampleGround`'s height. Out-of-range coordinates behave as in `solidIntervals`. Pure.
/// \pre `map` has at least one layer and `buildRegionIndex` has run since its regions changed.
[[nodiscard]] MilliMeterF64 topSurfaceHeight(GameMap const& map, MilliMeterF64 x_mm,
                                             MilliMeterF64 y_mm);

}  // namespace unbound
