/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/overview_terrain.hpp"

namespace unbound {

std::uint8_t OverviewTerrain::at(std::uint32_t col, std::uint32_t row) const {
    return shade[static_cast<std::size_t>(row) * cols + col];
}

}  // namespace unbound
