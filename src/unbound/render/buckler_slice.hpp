#pragma once

#include <array>
#include <vector>

// The 2D slice view's buckler shell: the guarded half of the capsule's slice as a polygon.
// Pure, standard library only; distances in millimetres.

namespace unbound::render {

/// \brief The front half of an upright stadium (the slice of an upright capsule through its
///   axis) as a convex polygon in the slice plane's (s, z) millimetres: the stadium of centre
///   (`centre_s_mm`, `centre_z_mm`), vertical core from `centre_z_mm - core_half_mm` to
///   `centre_z_mm + core_half_mm` and radius `radius_mm`, intersected with
///   `{p : dot(p - centre, (cut_s, cut_z)) >= 0}` and with `{p : p.z >= min_z_mm}`.
/// \pre `core_half_mm >= 0`, `radius_mm > 0`, `arc_segments >= 2`.
/// \detail Empty when `hypot(cut_s, cut_z) < 1e-6` (the cut normal across the slice) or when
///   the intersection has no area. Otherwise counter-clockwise in (s, z), no repeated vertex;
///   each half circle of the stadium is approximated by `arc_segments` chords whose vertices
///   lie on the circle, plus one vertex at the circle point farthest along the cut normal and
///   one at the point opposite it where those are not already vertices; the cut and the floor
///   add their crossing points exactly. Every vertex lies in both half-planes (to 1e-9 mm) and
///   within `radius_mm` (+1e-9) of the core; the stadium point farthest along the cut normal is
///   a vertex or lies on an edge. With `min_z_mm` at or below the stadium's lowest point the
///   polygon's area is half the chord-approximated stadium's (central symmetry). The length of
///   the cut normal does not matter. Pure.
[[nodiscard]] std::vector<std::array<double, 2>> bucklerSliceHalfStadium(
    double centre_s_mm, double centre_z_mm, double core_half_mm, double radius_mm, double cut_s,
    double cut_z, double min_z_mm, int arc_segments);

}  // namespace unbound::render
