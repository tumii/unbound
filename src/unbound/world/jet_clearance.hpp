/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "src/unbound/world/map_data.hpp"
#include "unbound/common/vec3.hpp"

namespace unbound {

/// \brief The result of a clearanceAlong march: whether a solid sample was
/// found and, if so, its distance from the start point along the cast
/// direction.
struct ClearanceHit {
    bool hit = false;
    double distance_mm = 0.0;
};

/// \brief Distance from `start_mm` along unit `direction` to the first solid map sample.
/// \pre `direction` is a unit vector; `range_mm > 0`; `step_mm > 0`; `probe_mm >= 0`; every layer
///   height of `map` is finite (MapLayer).
/// \detail Samples p_0 = start + direction*probe_mm, then p_k = start + direction*k*step_mm for
///   k = 1..floor(range_mm/step_mm). A sample is solid iff pointInSolidColumn(map, its x, y, z)
///   holds or structureContainsPoint holds for any map structure. Returns the first solid
///   sample's k*step (0 for p_0); `hit == false` when none is solid. A sample outside the map's
///   horizontal bounds is NOT air: the column reads the nearest edge column's solidity, so a cast
///   marching past the map edge keeps reading the edge column, not empty space. Pure -- a
///   function of (map, start, direction, range_mm, step_mm, probe_mm) only.
///   The result is exactly that of testing every sample against its column and every structure;
///   the march only leaves out tests that cannot hold. A structure is tested only at samples on
///   the stretch of the march that meets its `structureBounds` grown by 1 mm per face. When
///   `structureGridCovers(map.structure_grid, map.structures.size())`, a structure is tested only
///   if its grid box (structure_grid.hpp) meets the march. For a march of fewer than 3 samples,
///   that means the box contains the sample point. Otherwise the box meets the box of start_mm and
///   start_mm + direction * t_max (t_max = max(probe_mm, floor(range_mm / step_mm) * step_mm)), and
///   segmentMeetsBox holds for the segment over [0, t_max], both with the box grown by 1 mm per
///   face. Otherwise every structure is a candidate. The result is the same either way. A
///   sample's column is not tested when the sample lies in a clear terrain square: inside the
///   lattice of layer 0's grid, on a map whose layers all share that grid (or have none), and
///   with the sample's z outside the square's solid envelope: the bounds its layers' corner
///   heights give the layer-parity solids, plus, for every `k_solid` region listed at one of the
///   square's four corner vertices, the bound those heights give its span (`k_void` regions add
///   nothing). Safe to call from several threads at once.
[[nodiscard]] ClearanceHit clearanceAlong(GameMap const& map, Vec3<double> const& start_mm,
                                          Vec3<double> const& direction, double range_mm,
                                          double step_mm, double probe_mm);

}  // namespace unbound
