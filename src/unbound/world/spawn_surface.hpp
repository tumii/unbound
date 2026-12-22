/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "src/unbound/world/map_data.hpp"
#include "unbound/common/units.hpp"

namespace unbound {

/// \brief The surface a spawn at world (x, y) should stand on: the climbed ground or a higher
///   structure top.
/// \detail g = map.spawn_layer, or 0 when absent. The ground candidate starts at layer g's
///   height: sampleGround for g == 0, layerSurfaceAt(map, g, x, y) otherwise. When that height is
///   buried -- it lies inside a solid interval of solidIntervals(map, x, y) at least 1 mm below
///   that interval's top (lower bound absent or at most the height) -- it climbs to the top of
///   that one contiguous solid run; an interval with no top (rock to +infinity) leaves it where it
///   is. Where layer g is open (for g == 0 the usual case, and every cave column: the cave floor
///   is the top of the lowest run, with the cavern above it) the ground candidate is layer g's
///   height unchanged, so a spawn under a ceiling stays under it and never lands on the slab
///   above. Where layer g
///   lies inside a solid region (a solid fill between floor and ceiling under a mountain) it
///   becomes the top of that run, e.g. the upper terrain over the fill. The other candidates are
///   the top of every structure covering (x, y). Structure tops come from the grid's candidates
///   when structureGridCovers(map.structure_grid, map.structures.size()), else from every
///   structure; the result is the same. When (x, y) lies inside a spawn zone that carries
///   a `z_span` (the first such zone in map order, pointInOrOnPlanShape, boundary included for
///   every shape), the result is the highest candidate whose height lies within that span
///   (inclusive); if no candidate does, or no such zone covers (x, y), the highest candidate
///   overall. Box/wedge tops are exact. A tilted box or wedge (structureTilted)
///   contributes the top of its column span at (x, y) (structureColumnSpan's top_mm), nothing
///   where the column misses it. A capsule contributes the top of its column span at (x, y)
///   (structureColumnSpan's top_mm), nothing where the column misses it. A tapered box (any top
///   inset non-zero) contributes, at its yaw-local (x, y), the highest local height z in
///   [-half_z, half_z] at which (x, y) lies inside `boxSectionAt(box, z)`: the top z inside the
///   top rectangle (and, under an overhanging side with a negative inset, wherever the point is
///   under the top face), the height where the point meets a sloped side between the top
///   rectangle and the footprint for a positive inset, nothing where no height holds the point. An
///   arc, within its extrusion (|local y| <= length_mm / 2), contributes the highest point of its
///   wall cross-section on the vertical line at local x: the shell band between r_in and r_out
///   (arc_concave: radius_mm to radius_mm + thickness_mm; otherwise radius_mm - thickness_mm,
///   floored at 0, to radius_mm) intersected with the swept angles [sweep_start_rad,
///   sweep_start_rad + sweep_rad] (0 at local -z, increasing toward local +x; a sweep_rad >= 2*pi
///   is the full ring, so its top is center_z + sqrt(r_out^2 - x^2)); rounded lips are not
///   counted; nothing where the line misses the swept band. A sloped arc lifts that height by
///   slope * local y. A bend contributes the same for its cross-section in the meridian
///   half-plane through the plan-view point (bendMeridianAt): where that half-plane lies at a
///   revolution angle in [0, bend_rad], the highest point of the swept wall band on the vertical
///   line at in-plane coordinate s_mm, plus center_z; nothing elsewhere. A frustum (yaw
///   ignored) contributes its top height at (x, y), with rho the horizontal distance from its axis:
///   the flat top (center_z + half_z) when rho <= top_radius_mm; the conical side's height
///   `center_z - half_z + (radius_mm - rho) / (radius_mm - top_radius_mm) * 2 half_z` when
///   top_radius_mm < rho <= radius_mm (only possible when the bottom is the wider end); nothing
///   beyond. A sphere contributes `center_z + sqrt(R^2 - rho^2)` for rho <= R, nothing beyond.
///   Cost per call: the terrain column at (x, y), the spawn zones up to the first with a `z_span`
///   that covers it, and the top of each structure whose grid box meets the vertical line there,
///   or of every structure when the grid does not cover the map.
/// \pre Every tapered box in `map.structures` (boxIsTapered) has `half_z_mm > 0` (boxSectionAt
///   divides by it; the bake guarantees it through boxShapeValid). A plain box has no such
///   requirement. A tilted box or wedge has half extents > 0, and a tilted box boxShapeValid
///   (structureColumnSpan's precondition). `map.structure_grid` was built over `map.structures` as
///   they are now, or does not cover their count. A capsule has radius_mm > 0 and half_z_mm >= 0. A
///   set `spawn_layer` is even and below `layers.size()` (loadMap and bakeMap guarantee it);
///   undefined otherwise.
/// \todo ISSUE 26-07-31-03 Fix spawnSurfaceHeight for upper ledges
MilliMeterF64 spawnSurfaceHeight(GameMap const& map, MilliMeterF64 x_mm, MilliMeterF64 y_mm);

/// \brief How far below the top of a solid run a height must lie to count as buried in it, in
///   millimetres: `spawnSurfaceHeight`'s climb rule, and the tolerance within which a spawn
///   surface counts as layer 0's own.
inline constexpr double k_buried_tolerance_mm = 1.0;

}  // namespace unbound
