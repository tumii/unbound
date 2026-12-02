/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/layer_pair.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>

namespace unbound {

std::optional<std::size_t> boundedPairCeiling(GameMap const& map, std::size_t layer) {
    auto const opens = [&](std::size_t c) {
        return c % 2 == 1 && c + 1 < map.layers.size() && map.layers[c].pair_bounded;
    };
    if (layer >= map.layers.size()) return std::nullopt;
    if (opens(layer)) return layer;
    if (layer >= 2 && opens(layer - 1)) return layer - 1;
    return std::nullopt;
}

bool isBoundedPairFootprint(GameMap const& map, Region const& region) {
    if (region.sign != RegionSign::k_solid || region.extent != RegionExtent::k_layer_gap) {
        return false;
    }
    std::optional<std::size_t> const ceiling = boundedPairCeiling(map, region.base_layer);
    return ceiling.has_value() && *ceiling == region.base_layer;
}

bool pairSampleInUse(GameMap const& map, std::size_t ceiling_layer, std::uint32_t ix,
                     std::uint32_t iy) {
    if (map.layers.empty()) return false;
    MapLayer const& grid = map.layers[0];
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            std::int64_t const nx = static_cast<std::int64_t>(ix) + dx;
            std::int64_t const ny = static_cast<std::int64_t>(iy) + dy;
            if (nx < 0 || ny < 0 || nx >= grid.grid_width || ny >= grid.grid_height) continue;
            std::size_t const cell =
                static_cast<std::size_t>(ny) * grid.grid_width + static_cast<std::size_t>(nx);
            if (map.region_index_offsets.size() <= cell + 1) continue;
            for (std::uint32_t index = map.region_index_offsets[cell];
                 index < map.region_index_offsets[cell + 1]; ++index) {
                Region const& r = map.regions[map.region_index_ids[index]];
                if (r.base_layer == ceiling_layer && isBoundedPairFootprint(map, r)) return true;
            }
        }
    }
    return false;
}

}  // namespace unbound
