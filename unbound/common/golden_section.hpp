/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <numbers>

namespace unbound {

/// \brief Where `cost` is least in [`low`, `high`], by golden section: a callable double -> double
///   evaluated 42 times.
/// \pre `low <= high`; `cost` has one minimum in the interval. With several the result is near one
///   of them, not always the least.
/// \detail 40 steps shrink the interval to under 1e-8 of its width; the result is its middle, so it
///   never leaves [`low`, `high`]. Pure when `cost` is.
template <typename Cost>
[[nodiscard]] double goldenSectionMinimum(double low, double high, Cost const& cost) {
    constexpr int k_steps = 40;
    constexpr double k_golden = std::numbers::phi - 1.0;
    double left = high - (high - low) * k_golden;
    double right = low + (high - low) * k_golden;
    double left_cost = cost(left);
    double right_cost = cost(right);
    for (int step = 0; step < k_steps; ++step) {
        if (left_cost <= right_cost) {
            high = right;
            right = left;
            right_cost = left_cost;
            left = high - (high - low) * k_golden;
            left_cost = cost(left);
        } else {
            low = left;
            left = right;
            left_cost = right_cost;
            right = low + (high - low) * k_golden;
            right_cost = cost(right);
        }
    }
    return 0.5 * (low + high);
}

}  // namespace unbound
