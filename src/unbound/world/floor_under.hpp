/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <optional>

#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/volume_sample.hpp"
#include "unbound/common/units.hpp"

namespace unbound {

/// \brief The floor under a point: of the solid runs of the column at (x_mm, y_mm) that begin at
///   or below `z_mm`, the upper bound of the highest one that has an upper bound; nullopt when
///   there is none.
/// \detail Reads `solidIntervals(map, x_mm, y_mm)` bottom up. A run begins at or below `z_mm`
///   when it has no lower bound or its lower bound's height is <= `z_mm`. The walk ends at the
///   first run that begins above `z_mm` and at the first run without upper bound; the result is
///   the upper bound of the last run passed before that. So:
///   - on a single layer without regions it is that layer's surface at the column for every
///     `z_mm`, above, on or below the surface, with the height and normal `sampleGround` gives;
///   - above a slab it is the slab's top, in the cave under a slab the cave floor, inside a shaft
///     or pit its floor;
///   - at a height inside a solid run it is that run's top;
///   - a run that begins above `z_mm` (a ledge or a slab overhead) is never the floor;
///   - a run without upper bound that begins at or below `z_mm` (an unclosed ceiling) adds no
///     floor: the highest top below it counts, and nullopt when there is none.
///   The bound's normal is the layer's baked normal for a layer face and exactly +z for a region
///   top. A map without layers gives nullopt. Pure.
[[nodiscard]] std::optional<IntervalBound> floorUnder(GameMap const& map, MilliMeterF64 x_mm,
                                                      MilliMeterF64 y_mm, MilliMeterF64 z_mm);

}  // namespace unbound
