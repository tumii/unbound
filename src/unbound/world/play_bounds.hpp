/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstdint>
#include <optional>

#include "unbound/common/types.hpp"
#include "unbound/structure/layer_style.hpp"

namespace unbound {

/// \brief Which outline a play area has.
enum class PlayBoundsShape : std::uint8_t {
    k_rectangle = 0,  ///< [min_x_mm, max_x_mm] x [min_y_mm, max_y_mm]
    k_circle = 1,     ///< centre (center_x_mm, center_y_mm), radius radius_mm
};

/// \brief The play area in world millimetres: a suit's body centre is confined to it; projectiles
///   ignore it.
/// \detail World (0, 0) is the map's horizontal centre, as everywhere in GameMap. A rectangle
///   reads only the four min/max fields, a circle only centre and radius; the unused fields are
///   ignored. A well-formed value has min < max on both axes (rectangle) or radius_mm > 0
///   (circle); bake enforces it, nothing here checks it. The four rectangle fields come first so
///   `PlayBoundsMm{min_x, max_x, min_y, max_y}` is a rectangle.
struct PlayBoundsMm {
    double min_x_mm = 0.0;
    double max_x_mm = 0.0;
    double min_y_mm = 0.0;
    double max_y_mm = 0.0;
    PlayBoundsShape shape = PlayBoundsShape::k_rectangle;
    double center_x_mm = 0.0;
    double center_y_mm = 0.0;
    double radius_mm = 0.0;
    [[nodiscard]] constexpr bool operator==(PlayBoundsMm const&) const = default;
};

/// \brief How the play-area boundary is drawn: the grid line colour (alpha = line strength) and
///   the line spacing on the vertical faces, both on the tangent and on z.
/// \detail Defaults: purple (0.62, 0.20, 0.95, 1) at 1 m; no team colour uses purple. Read by
///   render only; the sim never sees it.
struct BoundsStyle {
    LayerRgba color{0.62f, 0.20f, 0.95f, 1.0f};
    double grid_spacing_mm = 1000.0;
    [[nodiscard]] constexpr bool operator==(BoundsStyle const&) const = default;
};

/// \brief A circular play area: shape k_circle with the given centre and radius, the rectangle
///   fields zero.
/// \pre `radius_mm > 0` (not checked).
[[nodiscard]] constexpr PlayBoundsMm circleBounds(double center_x_mm, double center_y_mm,
                                                  double radius_mm) {
    PlayBoundsMm bounds;
    bounds.shape = PlayBoundsShape::k_circle;
    bounds.center_x_mm = center_x_mm;
    bounds.center_y_mm = center_y_mm;
    bounds.radius_mm = radius_mm;
    return bounds;
}

/// \brief True when (x, y) lies inside `bounds`, edges inclusive.
/// \detail Rectangle: both coordinates within their [min, max]. Circle: `(x - cx)^2 + (y - cy)^2
///   <= radius^2`, evaluated in double.
[[nodiscard]] constexpr bool boundsContain(PlayBoundsMm const& bounds, double x_mm, double y_mm) {
    if (bounds.shape == PlayBoundsShape::k_circle) {
        double const dx = x_mm - bounds.center_x_mm;
        double const dy = y_mm - bounds.center_y_mm;
        return dx * dx + dy * dy <= bounds.radius_mm * bounds.radius_mm;
    }
    return x_mm >= bounds.min_x_mm && x_mm <= bounds.max_x_mm && y_mm >= bounds.min_y_mm &&
           y_mm <= bounds.max_y_mm;
}

/// \brief The axis-aligned rectangle enclosing `bounds`.
/// \detail A rectangle returns itself unchanged (shape and circle fields as given); a circle
///   returns a k_rectangle value [cx - r, cx + r] x [cy - r, cy + r] with the circle fields zero.
[[nodiscard]] constexpr PlayBoundsMm boundsAabb(PlayBoundsMm const& bounds) {
    if (bounds.shape != PlayBoundsShape::k_circle) return bounds;
    return PlayBoundsMm{
        bounds.center_x_mm - bounds.radius_mm, bounds.center_x_mm + bounds.radius_mm,
        bounds.center_y_mm - bounds.radius_mm, bounds.center_y_mm + bounds.radius_mm};
}

/// \brief A plan-view point in world millimetres.
struct BoundsPointMm {
    double x_mm = 0.0;
    double y_mm = 0.0;
    [[nodiscard]] constexpr bool operator==(BoundsPointMm const&) const = default;
};

/// \brief The point of `bounds` nearest to (x, y).
/// \detail A point boundsContain accepts is returned exactly unchanged. Rectangle: each
///   coordinate std::clamp'ed into its [min, max] independently (bit-identical to the per-axis
///   clamp step(), selectSpawn and the flag used before). Circle: the point on the circle along
///   the ray from the centre through (x, y), i.e. `c + (p - c) * r / |p - c|` with an IEEE sqrt;
///   it lies on the circle (within floating-point rounding) and `boundsContain` of it may be
///   false by one ulp, so callers compare the result with the input to detect a clamp, never
///   re-test containment.
/// \pre A well-formed `bounds` (see PlayBoundsMm).
[[nodiscard]] BoundsPointMm clampToBounds(PlayBoundsMm const& bounds, double x_mm, double y_mm);

/// \brief A whole-millimetre point of `bounds` near (x, y) that boundsContain always accepts --
///   the form an authoritative (integer-mm) position must take after a play-area clamp.
/// \detail Both coordinates of the result are whole numbers (std::llround rounding, halves away
///   from zero). Rectangle: each coordinate of clampToBounds is rounded and then clamped into
///   [ceil(min), floor(max)] of its axis. Circle: when (llround(x), llround(y)) lies inside, that
///   point is returned; otherwise clampToBounds is rounded the same way and, while the result is
///   still outside, each coordinate steps one millimetre toward the centre's coordinate on its
///   axis (an axis already equal to it stays), so the result is the rounded clamp point moved
///   inward by the fewest such steps. For a point outside the circle the result lies within
///   about 1.5 mm of the circle.
/// \pre A well-formed `bounds` with a whole mm inside it: rectangle `ceil(min) <= floor(max)` on
///   both axes; circle `radius_mm >= 1`.
[[nodiscard]] BoundsPointMm clampToBoundsWholeMm(PlayBoundsMm const& bounds, double x_mm,
                                                 double y_mm);

/// \brief Where the line `slice.origin + s * slice.direction` (x/y only, z ignored) enters and
///   leaves `bounds`: {s_enter, s_exit} with s_enter <= s_exit, or {nullopt, nullopt} when the
///   line misses.
/// \detail Rectangle: a ray/AABB slab clip (the 2D side view's former private helper). A
///   direction component with |v| < 1e-12 means the line runs parallel to that axis: it adds no
///   constraint when the origin's coordinate on that axis lies within the rectangle's range
///   (edges inclusive), and the line misses ({nullopt, nullopt}) when it lies outside. Circle:
///   the two roots of |o + s v - c| = r, i.e. the foot parameter of the perpendicular from the
///   centre plus and minus the half chord; a tangent line returns two equal values. `s` is in
///   units of `slice.direction`'s length (unit direction: millimetres).
/// \pre `(slice.direction.x, slice.direction.y) != (0, 0)`.
[[nodiscard]] std::array<std::optional<double>, 2> boundsLineCrossings(PlayBoundsMm const& bounds,
                                                                       Slice const& slice);

}  // namespace unbound
