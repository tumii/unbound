/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/rigid_plate.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <span>

namespace unbound::render3d {

RestingLine restingLine(std::span<double const> heights, std::span<double const> values) {
    RestingLine best{.a = *std::ranges::max_element(values), .b = 0.0};
    double best_gap = 0.0;
    for (double const value : values) best_gap += best.a - value;
    for (std::size_t p = 0; p < values.size(); ++p) {
        for (std::size_t q = p + 1; q < values.size(); ++q) {
            double const span = heights[p] - heights[q];
            if (std::fabs(span) < 1.0) continue;
            double const b = (values[p] - values[q]) / span;
            double const a = values[p] - (b * heights[p]);
            double total = 0.0;
            bool rests = true;
            for (std::size_t i = 0; i < values.size() && rests; ++i) {
                double const gap = a + (b * heights[i]) - values[i];
                rests = gap >= -1e-6;
                total += gap;
            }
            if (rests && total < best_gap) {
                best_gap = total;
                best = RestingLine{.a = a, .b = b};
            }
        }
    }
    return best;
}

}  // namespace unbound::render3d
