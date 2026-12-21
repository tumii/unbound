/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "src/unbound/overview/overview_structures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/structure_footprint.hpp"
#include "unbound/structure/structure_primitive.hpp"

// The map's overview structures split by the overview level they stand on, with corner bends
// drawn as ring segments instead of their bounding square, built once per map.

namespace unbound {

/// \brief The plan-view quads a flat overview draws for one structure.
/// \detail A corner bend (kind k_bend, bend_radius_mm > 0) gives n = max(1, ceil(bend_rad / (pi /
///   18))) ring segments of equal revolution angle d = bend_rad / n. Segment i spans revolution
///   angles yaw_rad + i d to yaw_rad + (i + 1) d about (center_x_mm, center_y_mm). Its corners,
///   counter-clockwise seen north-up, are: (inner, a0), (outer / cos(d / 2), a0), (outer / cos(d /
///   2), a1), (inner, a1), where (r, a) is the point at distance r in direction a from the centre.
///   - The shell radii are [rho_a, rho_b] = [radius_mm, radius_mm + thickness_mm] when
///     arc_concave, else [radius_mm - thickness_mm, radius_mm].
///   - m and M are the least and greatest sin(theta) over the section sweep theta in
///     [sweep_start_rad, sweep_start_rad + sweep_rad]: -1 and 1 when sweep_rad >= 2 pi; otherwise
///     taken over both ends and every odd multiple of pi / 2 inside the range.
///   - inner = max(0, bend_radius_mm + min(rho_a m, rho_b m)); outer = bend_radius_mm +
///     max(rho_a M, rho_b M).
///   So the quads together contain the plan projection of the tube, and each quad's outer edge
///   lies outside the outer circle. Every other structure (a bowl bend included) gives one quad,
///   structureFootprint(s).corners. Pure.
[[nodiscard]] std::vector<std::array<FootprintPoint, 4>> overviewQuads(StructurePrimitive const& s);

/// \brief One overview structure list per overview level.
struct OverviewStructureLevels {
    /// \brief levels[k] holds the entries drawn while the minimap shows level k.
    std::vector<OverviewStructures> levels;
    /// \brief levels[level] when level < levels.size(), else an empty list (a fixture or a map
    ///   without levels draws no structures instead of failing).
    [[nodiscard]] OverviewStructures const& at(std::uint32_t level) const;
};

/// \brief The map's overview structures split by the level they stand on.
/// \detail levels.size() == level_layers.size().
///   - A structure is skipped exactly when buildOverviewStructures skips it:
///     structureFootprint(s).top_z_mm < sampleGround(map, center_x_mm, center_y_mm).
///   - Each kept structure gives one entry per quad of overviewQuads(s), with the structure's
///     fill and the rim fill * k_overview_structure_rim_darken (alpha 1).
///   - Each entry goes to levels[k] for the greatest k with
///     layerSurfaceAt(map, level_layers[k], c).height_mm <= structureFootprint(s).top_z_mm, where
///     c is the mean of the entry's four corners. It goes to level 0 when no k qualifies.
///   - Within a level, entries keep map order, a bend's segments in order of i.
///   Built once per map. Cost: one ground sample per structure and one layer sample per entry
///   and level. Pure.
/// \pre level_layers is non-empty, ascending, even indices below map.layers.size()
///   (OverviewLevels::layers of this map); map as buildOverviewStructures requires.
[[nodiscard]] OverviewStructureLevels buildOverviewStructureLevels(
    GameMap const& map, std::span<std::uint32_t const> level_layers);

}  // namespace unbound
