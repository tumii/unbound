/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

/// \file
/// \brief The fit of a rigid plate onto a body: the straight line resting on a set of points.

#include <span>

namespace unbound::render3d {

/// \brief A line `value = a + b * height`.
struct RestingLine {
    double a = 0.0;
    double b = 0.0;
};

/// \brief The line resting on the points `(heights[i], values[i])` from above with the least
///   total gap: `a + b heights[i] >= values[i] - 1e-6` for every `i`, and the sum of `a + b
///   heights[i] - values[i]` is the smallest among the candidates.
/// \pre `heights.size() == values.size()`, not empty; every entry finite.
/// \detail Candidates: the level line through the largest value (`b = 0`), and every line through
///   two of the points whose heights differ by at least 1 (the unit of `heights`) that lies on
///   or above every point (within 1e-6). A two-point candidate replaces the best so far only when
///   its total gap is strictly smaller; pairs are visited in index order (`p < q`, `p` outer), so
///   ties keep the first found and the level line wins a tie against every pair. Consequences:
///   one point, or all heights within 1 of each other, gives the level line; points on one line
///   (heights at least 1 apart at two of them) give that line with total gap 0 (to rounding);
///   the result touches at least one point (gap at most 1e-6); adding a constant to every value
///   adds it to `a` and keeps `b`. Pure, deterministic.
[[nodiscard]] RestingLine restingLine(std::span<double const> heights,
                                      std::span<double const> values);

}  // namespace unbound::render3d
