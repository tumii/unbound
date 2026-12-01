/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "src/unbound/world/map_data.hpp"

namespace unbound {

/// \brief A flat floor at z = 0 mm: `2 * half_cells + 1` grid points a side, 2000 mm apart, centred
///   on the origin, one layer with straight-up normals, no structures, no regions, region index
///   built. The default is the 16 m floor.
/// \pre half_cells > 0.
[[nodiscard]] GameMap flatGroundMap(int half_cells = 4);

}  // namespace unbound
