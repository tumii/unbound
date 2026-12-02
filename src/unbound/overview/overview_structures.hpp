/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <vector>

#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/structure_footprint.hpp"
#include "unbound/structure/structure_style.hpp"

// The map's structures as the flat overviews (HUD minimap, 2D bird's-eye) draw them: their
// top-down footprint quad and colours, built once per map -- like world/overview_terrain.hpp, but
// for structures instead of the heightfield.

namespace unbound {

/// \brief How much darker than its own fill a structure's rim reads -- shared by
///   `buildOverviewStructures` (below) and render/minimap_layout.hpp's overview drawers, so both
///   leaves agree on one number.
inline constexpr float k_overview_structure_rim_darken = 0.6f;

/// \brief One structure as the flat overviews draw it: its footprint quad and colours.
struct OverviewStructure {
    std::array<FootprintPoint, 4> corners;
    LayerRgba fill;
    LayerRgba rim;
    friend bool operator==(OverviewStructure const&, OverviewStructure const&) = default;
};

/// \brief The map's once-per-map visible structure footprints; nullptr (as a pointer to this)
///   draws none.
using OverviewStructures = std::vector<OverviewStructure>;

/// \brief The map's structures that are visible from above, in map order. Built once per map.
/// \detail A structure is included iff `structureFootprint(s).top_z_mm >= sampleGround(map,
///   s.center_x_mm, s.center_y_mm).height_mm`. `fill = s.style.fill_color`; `rim =
///   {fill.r, fill.g, fill.b} * k_overview_structure_rim_darken` with alpha 1, whatever
///   `s.style.outline_color` holds (the flat overviews never draw the authored crease outline).
///   A map without structures yields an empty vector. Pure; cost is one ground sample per
///   structure.
/// \pre map.width_m > 0 && map.depth_m > 0 and at least one layer (sampleGround's own
/// precondition).
[[nodiscard]] OverviewStructures buildOverviewStructures(GameMap const& map);

}  // namespace unbound
