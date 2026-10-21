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
/// \pre `direction` is a unit vector; `range_mm > 0`; `step_mm > 0`; `probe_mm >= 0`.
/// \detail Samples p_0 = start + direction*probe_mm, then p_k = start + direction*k*step_mm for
///   k = 1..floor(range_mm/step_mm). A sample is solid iff its z lies within (inclusive) a
///   solidIntervals interval at its (x, y) -- a nullopt bound is unbounded -- or
///   structureContainsPoint holds for any map structure. Returns the first solid sample's k*step
///   (0 for p_0); `hit == false` when none is solid. A sample outside the map's horizontal bounds
///   is NOT air: solidIntervals clamps (x, y) to the nearest edge column and reports that
///   column's solidity, so a cast marching past the map edge keeps reading the edge column, not
///   empty space. Pure -- a function of (map, start, direction) only.
///   Structures whose `structureBounds` the sampled segment cannot reach are skipped without
///   changing the result. Safe to call from several threads at once.
[[nodiscard]] ClearanceHit clearanceAlong(GameMap const& map, Vec3<double> const& start_mm,
                                          Vec3<double> const& direction, double range_mm,
                                          double step_mm, double probe_mm);

}  // namespace unbound
