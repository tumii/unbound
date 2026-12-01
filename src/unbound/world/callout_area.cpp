/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/callout_area.hpp"

namespace unbound {

namespace {

// The third (0, 1 or 2) of [lo, hi] that `v` falls in; a zero or negative extent gives 1.
std::size_t thirdOf(double lo, double hi, double v) {
    double const extent = hi - lo;
    if (!(extent > 0.0)) return 1;
    if (v < lo + extent / 3.0) return 0;
    if (v < lo + 2.0 * extent / 3.0) return 1;
    return 2;
}

}  // namespace

std::size_t defaultCalloutCell(PlayBoundsMm const& bounds, double x_mm, double y_mm) {
    PlayBoundsMm const box = boundsAabb(bounds);
    std::size_t const column = thirdOf(box.min_x_mm, box.max_x_mm, x_mm);
    std::size_t const row = thirdOf(box.min_y_mm, box.max_y_mm, y_mm);
    return row * 3 + column;
}

bool calloutContains(MapCallout const& callout, double x_mm, double y_mm) {
    std::size_t const count = callout.outline.size();
    if (count < k_min_callout_vertices) return false;
    bool inside = false;
    for (std::size_t i = 0, j = count - 1; i < count; j = i++) {
        CalloutVertex const& a = callout.outline[i];
        CalloutVertex const& b = callout.outline[j];
        if ((a.y_mm > y_mm) != (b.y_mm > y_mm) &&
            x_mm < (b.x_mm - a.x_mm) * (y_mm - a.y_mm) / (b.y_mm - a.y_mm) + a.x_mm) {
            inside = !inside;
        }
    }
    return inside;
}

std::string_view calloutAt(GameMap const& map, double x_mm, double y_mm) {
    for (MapCallout const& callout : map.callouts) {
        if (calloutContains(callout, x_mm, y_mm)) return callout.name;
    }
    return k_default_callout_names[defaultCalloutCell(effectivePlayBounds(map), x_mm, y_mm)];
}

}  // namespace unbound
