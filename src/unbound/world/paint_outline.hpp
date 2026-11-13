#pragma once

#include <optional>
#include <span>
#include <string>

#include "src/unbound/world/terrain_paint.hpp"

namespace unbound {

/// The smallest nonzero |sweep_deg| an arc edge may have.
inline constexpr double k_min_paint_sweep_deg = 1.0;
/// The largest |sweep_deg| an arc edge may have (360 would close the arc on itself).
inline constexpr double k_max_paint_sweep_deg = 359.0;

/// \brief The circle an arc edge lies on, world millimetres.
struct PaintArcCircle {
    double center_x_mm = 0.0;
    double center_y_mm = 0.0;
    double radius_mm = 0.0;
};

/// \brief Conservative plan-view box of an outline, world millimetres.
struct PaintBoundsMm {
    double min_x_mm = 0.0;
    double min_y_mm = 0.0;
    double max_x_mm = 0.0;
    double max_y_mm = 0.0;
};

/// \brief The circle of the arc edge from `from` to `to` that turns through `from.sweep_deg`.
/// \pre `from.sweep_deg != 0`; `from` and `to` differ in x or y. Violated: unspecified result.
/// \detail With chord length L, midpoint m, left unit normal n of the chord (its direction turned
///   +90 degrees) and s = sweep in radians: radius = (L/2) / |sin(s/2)|, centre = m + n (L/2) /
///   tan(s/2). Both endpoints lie on the circle (radius from either equals radius_mm). A
///   positive sweep's arc runs counter-clockwise about the centre and lies right of the chord;
///   |sweep| = 180 puts the centre on the chord's midpoint.
[[nodiscard]] PaintArcCircle paintEdgeArc(PaintVertex const& from, PaintVertex const& to);

/// \brief Whether (x_mm, y_mm) lies inside the outline.
/// \pre `paintOutlineError(outline)` is empty. Violated: unspecified result.
/// \detail Even-odd: the half-open crossing parity of the chord polygon (pointInPolygon's rule in
///   plan_shape.hpp), flipped once for every arc edge whose circular segment holds the point (at
///   most radius_mm from the arc's centre and strictly on the arc's side of the chord line). With
///   two vertices the two chords coincide and their crossings cancel, so only the arcs count.
///   Orientation-independent: reversing the vertex order and negating every sweep gives the same
///   answer. Classification is promised for points at least 1 mm from the boundary
///   (paintOutlineDistanceMm >= 1); nearer, either answer is allowed.
[[nodiscard]] bool pointInPaintOutline(std::span<PaintVertex const> outline, double x_mm,
                                       double y_mm);

/// \brief Unsigned distance in millimetres from (x_mm, y_mm) to the nearest point of the outline's
///   boundary.
/// \pre `paintOutlineError(outline)` is empty. Violated: unspecified result.
/// \detail Minimum over the edges. Straight edge: distance to the segment. Arc edge: | |p - c| - r
/// |
///   when p's direction from the centre c lies inside the arc's angular span (from v_i - c, |s|
///   radians counter-clockwise for positive s, clockwise for negative), else the distance to the
///   nearer endpoint. Zero exactly on the boundary; a vertex is at distance 0.
[[nodiscard]] double paintOutlineDistanceMm(std::span<PaintVertex const> outline, double x_mm,
                                            double y_mm);

/// \brief A box that holds every point of the outline and of its inside.
/// \pre `paintOutlineError(outline)` is empty. Violated: unspecified result.
/// \detail Min/max over every vertex and, for each arc edge, over its circle's centre +- radius
///   in x and y. Not tight for arcs; every point with pointInPaintOutline true or
///   paintOutlineDistanceMm 0 lies inside it.
[[nodiscard]] PaintBoundsMm paintOutlineBounds(std::span<PaintVertex const> outline);

/// \brief Why `outline` is not a usable paint outline, or nullopt when it is.
/// \detail Checked in this order, first failure returned: fewer than 2 vertices ("needs at least 2
///   points"); a vertex with a non-finite x, y or sweep ("point <i> is not finite"); a nonzero
///   |sweep_deg| outside [k_min_paint_sweep_deg, k_max_paint_sweep_deg] ("point <i> has sweep_deg
///   outside +-[1, 359]", numbers from the constants); consecutive vertices at equal x and y, the
///   last and first included ("points <i> and <j> coincide", j = (i + 1) mod n); exactly two
///   vertices and either edge straight ("a two-point outline needs two arcs"); three or more
///   vertices, all edges straight, chord polygon of zero signed area ("encloses no area").
///   A self-intersecting outline is accepted (the even-odd rule decides).
[[nodiscard]] std::optional<std::string> paintOutlineError(std::span<PaintVertex const> outline);

}  // namespace unbound
