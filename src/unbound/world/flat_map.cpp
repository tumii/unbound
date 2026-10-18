#include "src/unbound/world/flat_map.hpp"

#include <cstddef>
#include <cstdint>
#include <utility>

namespace unbound {

namespace {

constexpr std::uint32_t k_grid_points = 9;
constexpr double k_cell_mm = 2000.0;

}  // namespace

/// \brief Builds the flat floor described in the header.
GameMap flatGroundMap() {
    GameMap map;
    map.cell_size_m = k_cell_mm / 1000.0;
    map.width_m = static_cast<double>(k_grid_points - 1) * k_cell_mm / 1000.0;
    map.depth_m = map.width_m;
    MapLayer layer;
    layer.grid_width = k_grid_points;
    layer.grid_height = k_grid_points;
    std::size_t const cells = static_cast<std::size_t>(k_grid_points) * k_grid_points;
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
