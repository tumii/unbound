#pragma once

#include <cstdint>
#include <vector>

#include "src/unbound/world/map_data.hpp"

// The one terrain source every top-down overview draws from: the HUD
// minimap (render/hud.cpp), the 2D bird's-eye (render/renderer.cpp) and the
// browser watch view (serve/config_server.cpp) all shade the SAME grid,
// built once per map -- never re-sampled per frame or per query.

namespace unbound {

/// \brief Grid size (cells per axis) every overview consumer builds and transmits: the HUD
///   minimap, the 2D bird's-eye and the browser watch view all draw this one grid.
inline constexpr std::uint32_t k_overview_terrain_cells = 48;
/// \brief Shade -> grey mapping shared by every overview drawer: `k_overview_shade_floor +
///   k_overview_shade_span * shade / 255`, blue channel scaled by 0.9.
inline constexpr int k_overview_shade_floor = 40;
inline constexpr int k_overview_shade_span = 180;

/// \brief A map's top-down height shading, sampled once per map: `cols` x `rows` bytes, row-major
///   (row = y outer, col = x inner), 0 = the lowest sampled height, 255 = the highest.
/// \todo ISSUE 26-09-05-02 Fix minimap terrain, aspect, structure contrast and heading
struct OverviewTerrain {
    std::uint32_t cols = 0;
    std::uint32_t rows = 0;
    std::int32_t map_width_mm = 0;
    std::int32_t map_depth_mm = 0;
    std::vector<std::uint8_t> shade;

    /// \brief Shade at `(col, row)`.
    /// \pre col < cols && row < rows.
    [[nodiscard]] std::uint8_t at(std::uint32_t col, std::uint32_t row) const;
};

/// \brief Samples the top surface of `map` (`topSurfaceHeight`) at the centre of each of `cols` x
///   `rows` equal cells covering the map's full horizontal extent (cell (c, r) centre is
///   `x = -width/2 + (c + 0.5) * width / cols`, same for y) and normalises the heights to 0..255
///   against THIS map's sampled min/max.
/// \detail Each cell's byte is `floor(clamp((h - min) / range, 0, 1) * 255)` (clamped, then
///   truncated), where `h` is the cell's height, `min`/`max` the sampled extremes and
///   `range = max(1 mm, max - min)`. A map whose sampled heights span less than 1 mm (flat) yields
///   all zeros -- the range is floored at 1 mm, never divided by zero.
///   `map_width_mm`/`map_depth_mm` are `llround(map.width_m * 1000)` / depth likewise. Pure; cost
///   is `cols * rows` column queries, which is why callers build it ONCE per map, never per frame.
/// \pre cols >= 1 && rows >= 1; map.width_m > 0 && map.depth_m > 0 and map has at least one layer
///   (violations are undefined -- every real map satisfies this by bake).
[[nodiscard]] OverviewTerrain buildOverviewTerrain(GameMap const& map, std::uint32_t cols,
                                                   std::uint32_t rows);

}  // namespace unbound
