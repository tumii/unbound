/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/slice_ground.hpp"

#include <cstddef>
#include <utility>

#include "src/unbound/world/volume_sample.hpp"
#include "unbound/common/units.hpp"

namespace unbound::render {

std::vector<SliceColumn> sliceGroundColumns(GameMap const& map, Slice const& slice,
                                            double s_begin_mm, double s_end_mm, int samples) {
    std::vector<SliceColumn> columns;
    columns.reserve(static_cast<std::size_t>(samples) + 1);
    for (int i = 0; i <= samples; ++i) {
        double const s = s_begin_mm + (s_end_mm - s_begin_mm) * i / samples;
        double const world_x = slice.origin.x + slice.direction.x * s;
        double const world_y = slice.origin.y + slice.direction.y * s;
        SliceColumn column;
        column.s_mm = s;
        for (SolidInterval const& interval : solidIntervals(map, world_x * mm, world_y * mm)) {
            SliceSpan span;
            if (interval.lower) span.bottom_mm = interval.lower->height_mm.numerical_value_in(mm);
            if (interval.upper) span.top_mm = interval.upper->height_mm.numerical_value_in(mm);
            column.spans.push_back(span);
        }
        columns.push_back(std::move(column));
    }
    return columns;
}

}  // namespace unbound::render
