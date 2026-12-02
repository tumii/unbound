/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "src/unbound/render/terrain_mesh.hpp"
#include "src/unbound/render/view_cull.hpp"

// Bounding sphere of a terrain chunk for view culling in TerrainRenderer. Pure; world millimetres.

namespace unbound::render3d {

/// \brief The bounding sphere of `chunk`'s vertex positions, world millimetres.
/// \detail The centre is the centre of the axis-aligned box of the positions and the radius the
///   largest distance from it to a position, so every vertex lies within `radius_mm` of
///   `center_mm` (up to rounding of the last bit) and at least one lies on the sphere. The
///   indices are not read. A chunk without vertices gives the default sphere (centre zero,
///   radius 0); one vertex gives that vertex and radius 0. Pure.
[[nodiscard]] BoundingSphere terrainChunkSphere(TerrainChunk const& chunk);

}  // namespace unbound::render3d
