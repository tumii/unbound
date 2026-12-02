/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/knowledge_marker.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace unbound::render {

std::vector<BoxCorner> knowledgeCorners(int quarters) {
    constexpr std::array<BoxCorner, 4> k_fill_order{BoxCorner::k_top_left, BoxCorner::k_bottom_left,
                                                    BoxCorner::k_bottom_right,
                                                    BoxCorner::k_top_right};
    auto const count = static_cast<std::size_t>(std::clamp(quarters, 0, 4));
    return {k_fill_order.begin(), k_fill_order.begin() + static_cast<std::ptrdiff_t>(count)};
}

MarkerBox markerBox(float base_x, float base_y, float top_x, float top_y) {
    float const dx = top_x - base_x;
    float const dy = top_y - base_y;
    float const projected_len = std::sqrt(dx * dx + dy * dy);
    float const half_width =
        std::max(k_marker_half_width_min_px, k_marker_half_width_frac * projected_len);
    float const cx = (base_x + top_x) * 0.5f;
    return MarkerBox{cx - half_width, std::min(base_y, top_y), cx + half_width,
                     std::max(base_y, top_y)};
}

}  // namespace unbound::render
