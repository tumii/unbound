/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <string_view>

#include "src/unbound/world/map_callout.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/play_bounds.hpp"

namespace unbound {

/// \brief The nine default callout names by cell index (row * 3 + column; row 0 is the southern
///   third, the lowest y; column 0 the western third, the lowest x): "South West", "South",
///   "South East", "West", "Center", "East", "North West", "North", "North East".
inline constexpr std::array<std::string_view, 9> k_default_callout_names{
    "South West", "South",      "South East", "West",      "Center",
    "East",       "North West", "North",      "North East"};

/// \brief The default cell index (row * 3 + column) of the plan point (x_mm, y_mm) over `bounds`.
/// \detail The cells cut boundsAabb(bounds) into equal thirds per axis. With w = max_x - min_x:
///   column 0 when x_mm < min_x + w / 3, column 1 when x_mm < min_x + 2 * w / 3, else column 2;
///   the row is the same rule on y with h = max_y - min_y (row 0 south). A point on a cut belongs
///   to the higher column or row. A point outside the box falls in the nearest edge cell (x below
///   min_x is column 0, x at or beyond max_x column 2). An axis of zero extent gives column 1
///   (or row 1) for every point. Pure.
[[nodiscard]] std::size_t defaultCalloutCell(PlayBoundsMm const& bounds, double x_mm, double y_mm);

/// \brief Whether the plan point (x_mm, y_mm) lies inside `callout.outline` by the even-odd rule.
/// \detail An outline of fewer than k_min_callout_vertices vertices contains nothing. A point
///   exactly on an edge or a vertex may go either way. Pure.
[[nodiscard]] bool calloutContains(MapCallout const& callout, double x_mm, double y_mm);

/// \brief The callout name of the plan point (x_mm, y_mm) on `map`.
/// \detail The name of the first callout in `map.callouts` (map order) that contains the point
///   (calloutContains); when none does, and always on a map without callouts,
///   k_default_callout_names[defaultCalloutCell(effectivePlayBounds(map), x_mm, y_mm)]. Plan view:
///   no height is read. The view points into `map.callouts` or the static table and stays valid
///   while `map` lives unchanged. Pure.
[[nodiscard]] std::string_view calloutAt(GameMap const& map, double x_mm, double y_mm);

}  // namespace unbound
