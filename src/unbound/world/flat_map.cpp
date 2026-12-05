/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/flat_map.hpp"

#include <cstddef>
#include <cstdint>
#include <utility>

namespace unbound {

namespace {

constexpr double k_cell_mm = 2000.0;

}  // namespace

/// \brief Builds the flat floor described in the header.
GameMap flatGroundMap(int half_cells) {
    std::uint32_t const grid_points = 2 * static_cast<std::uint32_t>(half_cells) + 1;
    GameMap map;
    map.cell_size_m = k_cell_mm / 1000.0;
    map.width_m = static_cast<double>(grid_points - 1) * k_cell_mm / 1000.0;
    map.depth_m = map.width_m;
    MapLayer layer;
    layer.grid_width = grid_points;
    layer.grid_height = grid_points;
    std::size_t const cells = static_cast<std::size_t>(grid_points) * grid_points;
    layer.heights_m.assign(cells, 0.0f);
    layer.normals_xyz_m.assign(cells * 3, 0.0f);
    for (std::size_t i = 0; i < cells; ++i) {
        layer.normals_xyz_m[i * 3 + 2] = 1.0f;
    }
    map.layers.push_back(std::move(layer));
    buildRegionIndex(&map);
    return map;
}

}  // namespace unbound
