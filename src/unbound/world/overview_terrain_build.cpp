/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/overview_terrain_build.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

#include "src/unbound/world/overview_surface.hpp"
#include "unbound/common/units.hpp"

namespace unbound {

OverviewTerrain buildOverviewTerrainOnLayer(GameMap const& map, std::uint32_t g, std::uint32_t cols,
                                            std::uint32_t rows) {
    OverviewTerrain terrain;
    terrain.cols = cols;
    terrain.rows = rows;
    terrain.map_width_mm = static_cast<std::int32_t>(std::llround(map.width_m * 1000.0));
    terrain.map_depth_mm = static_cast<std::int32_t>(std::llround(map.depth_m * 1000.0));

    double const half_width_mm = map.width_m * 1000.0 / 2.0;
    double const half_depth_mm = map.depth_m * 1000.0 / 2.0;
    double const cell_w = (2.0 * half_width_mm) / static_cast<double>(cols);
    double const cell_h = (2.0 * half_depth_mm) / static_cast<double>(rows);

    std::vector<double> heights(static_cast<std::size_t>(cols) * rows);
    double min_height = 1e18;
    double max_height = -1e18;
    for (std::uint32_t row = 0; row < rows; ++row) {
        double const world_y = -half_depth_mm + (row + 0.5) * cell_h;
        for (std::uint32_t col = 0; col < cols; ++col) {
            double const world_x = -half_width_mm + (col + 0.5) * cell_w;
            double const h = toMillimetersF64(overviewSurfaceHeightOnLayer(
                map, g, milliMetersF64(world_x), milliMetersF64(world_y)));
            heights[static_cast<std::size_t>(row) * cols + col] = h;
            min_height = std::min(min_height, h);
            max_height = std::max(max_height, h);
        }
    }
    double const height_range = std::max(1.0, max_height - min_height);

    terrain.shade.resize(static_cast<std::size_t>(cols) * rows);
    for (std::size_t i = 0; i < heights.size(); ++i) {
        double const t = (heights[i] - min_height) / height_range;
        terrain.shade[i] = static_cast<std::uint8_t>(std::clamp(t, 0.0, 1.0) * 255.0);
    }
    return terrain;
}

OverviewTerrain buildOverviewTerrain(GameMap const& map, std::uint32_t cols, std::uint32_t rows) {
    return buildOverviewTerrainOnLayer(map, defaultOverviewLayer(map), cols, rows);
}

}  // namespace unbound
