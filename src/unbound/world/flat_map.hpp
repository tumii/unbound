#pragma once

#include "src/unbound/world/map_data.hpp"

namespace unbound {

/// \brief A flat floor at z = 0 mm: 9x9 grid points 2000 mm apart (16 m x 16 m centred on the
///   origin), one layer with straight-up normals, no structures, no regions, region index built.
/// \detail Solid ground under the origin for anything that needs a neutral stage (the model shot,
///   a viewer's default spawn); the height is 0 mm everywhere inside the extent.
[[nodiscard]] GameMap flatGroundMap();

}  // namespace unbound
