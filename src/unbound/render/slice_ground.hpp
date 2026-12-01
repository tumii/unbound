/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <optional>
#include <vector>

#include "src/unbound/world/map_data.hpp"
#include "unbound/common/types.hpp"

namespace unbound::render {

/// \brief One solid run of a slice column, world z in mm; nullopt = unbounded that way.
struct SliceSpan {
    std::optional<double> bottom_mm;  ///< the run's ceiling face (lower bound), nullopt = -inf
    std::optional<double> top_mm;     ///< the run's standable top (upper bound), nullopt = +inf
};

/// \brief One sample of the slice: its slice coordinate and its solid runs, ascending in z.
struct SliceColumn {
    double s_mm = 0.0;
    std::vector<SliceSpan> spans;
};

/// \brief The solid runs along `slice` from slice coordinate `s_begin_mm` to `s_end_mm` at
///   `samples + 1` evenly spaced columns (both ends included).
/// \detail Column i has s = s_begin_mm + (s_end_mm - s_begin_mm) * i / samples and samples the
///   world point slice.origin + slice.direction * s (x, y only). Its spans are
///   world/volume_sample.hpp's solidIntervals there, in that order: bottom_mm = the interval's
///   `lower` height, top_mm = its `upper` height (nullopt where the bound is absent). So a plain
///   heightfield column is one span {nullopt, layer-0 height}, and a column whose lower layers lie
///   buried under the top layer (merged by solidIntervals) is one span up to the top layer. Pure.
/// \pre samples >= 1; s_end_mm > s_begin_mm; slice.direction is a horizontal unit vector.
[[nodiscard]] std::vector<SliceColumn> sliceGroundColumns(GameMap const& map, Slice const& slice,
                                                          double s_begin_mm, double s_end_mm,
                                                          int samples);

}  // namespace unbound::render
