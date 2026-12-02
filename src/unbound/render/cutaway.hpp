/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <optional>
#include <vector>

#include "src/unbound/world/map_data.hpp"

// The ceiling cutaway of the top views: which ground layer the map-select camera and a free camera
// above the terrain cut the map down to, and which structures, features and region walls that cut
// hides. Pure functions over a GameMap; the renderers build their cutaway draws from them once per
// map.

namespace unbound::render3d {

/// \brief How far above the ground of the cutaway layer a structure's lowest point may lie and
///   still count as touching it, in mm.
inline constexpr double k_cutaway_touch_mm = 250.0;

/// \brief The ground layer the top views cut the map down to, or nullopt when nothing lies above
///   it.
/// \detail Without spawn zones: g = map.spawn_layer, or 0 when absent. With spawn zones: g is the
///   maximum over the zones of the highest even layer whose layerSurfaceAt height at the zone's
///   sample point p is at most spawnSurfaceHeight(map, p) + k_buried_tolerance_mm (0 when no even
///   layer is that low). p is a circle's centre, a wall's segment midpoint, or the vertex average
///   of a polygon (a polygon without vertices samples (0, 0)). Returns nullopt when
///   g + 1 >= map.layers.size() (also for a map without layers). Pure.
/// \pre buildRegionIndex has run since the map's regions changed; spawnSurfaceHeight's
///   preconditions hold.
[[nodiscard]] std::optional<std::size_t> cutawayLayer(GameMap const& map);

/// \brief Whether this frame draws the cutaway: `map_select`, or a free camera whose height
///   `override_z_mm` lies strictly above `terrain_top_mm`.
/// \detail nullopt `override_z_mm` (no free camera) with `map_select` false gives false; a camera
///   exactly at `terrain_top_mm` gives false. Pure.
[[nodiscard]] bool cutawayActive(bool map_select, std::optional<double> override_z_mm,
                                 double terrain_top_mm);

/// \brief For each of map.structures, whether the cutaway at `layer` hides it.
/// \detail Size map.structures.size(). Entry i is true when structureBounds(s).min_mm.z > G +
///   k_cutaway_touch_mm, G the maximum of layerSurfaceAt(map, layer, x, y) over the lattice x_i =
///   min.x + i (max.x - min.x) / nx (i = 0..nx, nx = max(1, ceil((max.x - min.x) / cell_mm))), y
///   likewise, over structureBounds(s)'s x and y range, cell_mm = map.cell_size_m * 1000. So a
///   structure resting on or sunk into that ground, or reaching into a slope of it anywhere under
///   its bounds, is kept; one hanging from a ceiling or standing on a slab above is hidden. Pure.
/// \pre layer < map.layers.size(); map.cell_size_m > 0; structureBounds' preconditions.
[[nodiscard]] std::vector<bool> structuresHiddenInCutaway(GameMap const& map, std::size_t layer);

/// \brief For each of map.features, whether the cutaway hides it: its run is non-empty and every
///   structure of the run is hidden in `structures_hidden`.
/// \detail Size map.features.size(); a feature with an empty run is kept. Pure.
/// \pre structures_hidden.size() == map.structures.size(); every feature's run lies inside
///   structures_hidden.
[[nodiscard]] std::vector<bool> featuresHiddenInCutaway(GameMap const& map,
                                                        std::vector<bool> const& structures_hidden);

/// \brief A copy of `map` without the regions lying wholly above layer `layer`: every region
///   whose extent is not k_z_span and whose base_layer > layer is dropped; the rest keep their
///   order, region_points is unchanged, and buildRegionIndex has run on the copy.
/// \detail Region walls built from it (buildRegionWallMesh, buildStyledRegionWallMesh) are the
///   walls the cutaway draws. Pure.
/// \pre buildRegionIndex's preconditions on `map`.
[[nodiscard]] GameMap cutawayWallMap(GameMap const& map, std::size_t layer);

}  // namespace unbound::render3d
