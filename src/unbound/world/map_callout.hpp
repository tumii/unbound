/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace unbound {

/// \brief One outline vertex of a callout area: world plan view, millimetres.
/// \detail Equality compares both coordinates.
struct CalloutVertex {
    double x_mm = 0.0;
    double y_mm = 0.0;

    /// \brief Field-wise equality.
    friend bool operator==(CalloutVertex const&, CalloutVertex const&) = default;
};

/// \brief A named plan-view area a map authors for location callouts (e.g. "West Aqueduct").
/// \detail `outline` is a closed polygon (the last vertex joins the first), inside by the
///   even-odd rule; plan view only (no z). A baked map's callouts satisfy: `name` is 1 to
///   k_max_callout_name_bytes bytes of printable ASCII (0x20..0x7E), names are distinct, and
///   `outline` holds k_min_callout_vertices to k_max_callout_vertices vertices (bakeMap rejects
///   anything else). Never read by the sim or render. Equality compares every field.
struct MapCallout {
    std::string name;
    std::vector<CalloutVertex> outline;

    /// \brief Field-wise equality.
    friend bool operator==(MapCallout const&, MapCallout const&) = default;
};

/// The longest callout name in bytes: the longest spot chat line with a name of this length stays
/// under the chat text limit.
inline constexpr std::size_t k_max_callout_name_bytes = 32;

/// The fewest outline vertices of a callout (a polygon).
inline constexpr std::size_t k_min_callout_vertices = 3;

/// The most outline vertices of a callout; also the guard loadMap applies to a vertex count.
inline constexpr std::size_t k_max_callout_vertices = 64;

}  // namespace unbound
