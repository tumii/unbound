#pragma once

#include <array>
#include <vector>

#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/structure_footprint.hpp"
#include "src/unbound/world/structure_style.hpp"

// The map's structures as the flat overviews (HUD minimap, 2D bird's-eye) draw them: their
// top-down footprint quad and colours, built once per map -- like world/overview_terrain.hpp, but
// for structures instead of the heightfield.

namespace unbound {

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
///   s.style.outline_color` when its `a > 0`, else `{fill.r * 0.6, fill.g * 0.6, fill.b * 0.6, 1}`
///   (render/minimap_layout.hpp's k_overview_structure_rim_darken is this 0.6). A map without
///   structures yields an empty vector. Pure; cost is one ground sample per structure.
/// \pre map.width_m > 0 && map.depth_m > 0 and at least one layer (sampleGround's own
/// precondition).
[[nodiscard]] OverviewStructures buildOverviewStructures(GameMap const& map);

}  // namespace unbound
