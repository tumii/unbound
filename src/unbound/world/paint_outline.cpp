/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/paint_outline.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace unbound {

namespace {

/// \brief The vertex after index `i` in the closed loop of `n` vertices.
std::size_t nextIndex(std::size_t i, std::size_t n) { return (i + 1) % n; }

/// \brief Cross product of the chord a->b with a->(px, py); positive when p is left of the chord.
double chordSide(PaintVertex const& a, PaintVertex const& b, double px, double py) {
    return (b.x_mm - a.x_mm) * (py - a.y_mm) - (b.y_mm - a.y_mm) * (px - a.x_mm);
}

/// \brief Distance from (px, py) to the segment a-b.
double segmentDistance(PaintVertex const& a, PaintVertex const& b, double px, double py) {
    double const dx = b.x_mm - a.x_mm;
    double const dy = b.y_mm - a.y_mm;
    double const len2 = dx * dx + dy * dy;
    double t = len2 > 0.0 ? ((px - a.x_mm) * dx + (py - a.y_mm) * dy) / len2 : 0.0;
    t = std::clamp(t, 0.0, 1.0);
    return std::hypot(px - (a.x_mm + t * dx), py - (a.y_mm + t * dy));
}

/// \brief Distance from (px, py) to the arc edge a->b turning through a.sweep_deg.
/// \detail The angle from a - c to p - c is measured in the arc's turning direction and wrapped to
///   [0, 2 pi); within |s| the radial distance applies, else the nearer endpoint's.
double arcDistance(PaintVertex const& a, PaintVertex const& b, double px, double py) {
    PaintArcCircle const c = paintEdgeArc(a, b);
    double const ax = a.x_mm - c.center_x_mm;
    double const ay = a.y_mm - c.center_y_mm;
    double const qx = px - c.center_x_mm;
    double const qy = py - c.center_y_mm;
    double const sign = a.sweep_deg > 0.0 ? 1.0 : -1.0;
    double angle = std::atan2(sign * (ax * qy - ay * qx), ax * qx + ay * qy);
    if (angle < 0.0) angle += 2.0 * std::numbers::pi;
    double const span = std::abs(a.sweep_deg) * std::numbers::pi / 180.0;
    if (angle <= span) return std::abs(std::hypot(qx, qy) - c.radius_mm);
    return std::min(std::hypot(px - a.x_mm, py - a.y_mm), std::hypot(px - b.x_mm, py - b.y_mm));
}

}  // namespace

PaintArcCircle paintEdgeArc(PaintVertex const& from, PaintVertex const& to) {
    double const dx = to.x_mm - from.x_mm;
    double const dy = to.y_mm - from.y_mm;
    double const length = std::hypot(dx, dy);
    double const half = length / 2.0;
    double const s = from.sweep_deg * std::numbers::pi / 180.0;
    double const nx = -dy / length;
    double const ny = dx / length;
    double const offset = half / std::tan(s / 2.0);
    return PaintArcCircle{
        .center_x_mm = (from.x_mm + to.x_mm) / 2.0 + nx * offset,
        .center_y_mm = (from.y_mm + to.y_mm) / 2.0 + ny * offset,
        .radius_mm = half / std::abs(std::sin(s / 2.0)),
    };
}

bool pointInPaintOutline(std::span<PaintVertex const> outline, double x_mm, double y_mm) {
    std::size_t const n = outline.size();
    bool inside = false;
    for (std::size_t i = 0, j = n - 1; i < n; j = i++) {
        PaintVertex const& a = outline[i];
        PaintVertex const& b = outline[j];
        bool const crosses =
            (a.y_mm > y_mm) != (b.y_mm > y_mm) &&
            x_mm < (b.x_mm - a.x_mm) * (y_mm - a.y_mm) / (b.y_mm - a.y_mm) + a.x_mm;
        if (crosses) inside = !inside;
    }
    for (std::size_t i = 0; i < n; ++i) {
        PaintVertex const& a = outline[i];
        if (a.sweep_deg == 0.0) continue;
        PaintVertex const& b = outline[nextIndex(i, n)];
        PaintArcCircle const c = paintEdgeArc(a, b);
        if (std::hypot(x_mm - c.center_x_mm, y_mm - c.center_y_mm) > c.radius_mm) continue;
        double side = chordSide(a, b, x_mm, y_mm);
        if (side == 0.0) {
            double const dy = b.y_mm - a.y_mm;
            side = dy != 0.0 ? -dy : b.x_mm - a.x_mm;
        }
        bool const on_arc_side = a.sweep_deg > 0.0 ? side < 0.0 : side > 0.0;
        if (on_arc_side) inside = !inside;
    }
    return inside;
}

double paintOutlineDistanceMm(std::span<PaintVertex const> outline, double x_mm, double y_mm) {
    std::size_t const n = outline.size();
    double best = INFINITY;
    for (std::size_t i = 0; i < n; ++i) {
        PaintVertex const& a = outline[i];
        PaintVertex const& b = outline[nextIndex(i, n)];
        double const d =
            a.sweep_deg == 0.0 ? segmentDistance(a, b, x_mm, y_mm) : arcDistance(a, b, x_mm, y_mm);
        best = std::min(best, d);
    }
    return best;
}

PaintBoundsMm paintOutlineBounds(std::span<PaintVertex const> outline) {
    PaintBoundsMm box{
        .min_x_mm = INFINITY, .min_y_mm = INFINITY, .max_x_mm = -INFINITY, .max_y_mm = -INFINITY};
    std::size_t const n = outline.size();
    for (std::size_t i = 0; i < n; ++i) {
        PaintVertex const& a = outline[i];
        box.min_x_mm = std::min(box.min_x_mm, a.x_mm);
        box.min_y_mm = std::min(box.min_y_mm, a.y_mm);
        box.max_x_mm = std::max(box.max_x_mm, a.x_mm);
        box.max_y_mm = std::max(box.max_y_mm, a.y_mm);
        if (a.sweep_deg == 0.0) continue;
        PaintArcCircle const c = paintEdgeArc(a, outline[nextIndex(i, n)]);
        box.min_x_mm = std::min(box.min_x_mm, c.center_x_mm - c.radius_mm);
        box.min_y_mm = std::min(box.min_y_mm, c.center_y_mm - c.radius_mm);
        box.max_x_mm = std::max(box.max_x_mm, c.center_x_mm + c.radius_mm);
        box.max_y_mm = std::max(box.max_y_mm, c.center_y_mm + c.radius_mm);
    }
    return box;
}

std::optional<std::string> paintOutlineError(std::span<PaintVertex const> outline) {
    std::size_t const n = outline.size();
    if (n < 2) return "needs at least 2 points";
    for (std::size_t i = 0; i < n; ++i) {
        PaintVertex const& v = outline[i];
        if (!std::isfinite(v.x_mm) || !std::isfinite(v.y_mm) || !std::isfinite(v.sweep_deg)) {
            return "point " + std::to_string(i) + " is not finite";
        }
        double const sweep = std::abs(v.sweep_deg);
        if (sweep != 0.0 && (sweep < k_min_paint_sweep_deg || sweep > k_max_paint_sweep_deg)) {
            return "point " + std::to_string(i) + " has sweep_deg outside +-[" +
                   std::to_string(static_cast<int>(k_min_paint_sweep_deg)) + ", " +
                   std::to_string(static_cast<int>(k_max_paint_sweep_deg)) + "]";
        }
    }
    for (std::size_t i = 0; i < n; ++i) {
        std::size_t const j = nextIndex(i, n);
        if (outline[i].x_mm == outline[j].x_mm && outline[i].y_mm == outline[j].y_mm) {
            return "points " + std::to_string(i) + " and " + std::to_string(j) + " coincide";
        }
    }
    if (n == 2) {
        if (outline[0].sweep_deg == 0.0 || outline[1].sweep_deg == 0.0) {
            return "a two-point outline needs two arcs";
        }
        return std::nullopt;
    }
    bool const all_straight =
        std::ranges::all_of(outline, [](PaintVertex const& v) { return v.sweep_deg == 0.0; });
    if (all_straight) {
        double twice_area = 0.0;
        for (std::size_t i = 0; i < n; ++i) {
            PaintVertex const& a = outline[i];
            PaintVertex const& b = outline[nextIndex(i, n)];
            twice_area += a.x_mm * b.y_mm - b.x_mm * a.y_mm;
        }
        if (twice_area == 0.0) return "encloses no area";
    }
    return std::nullopt;
}

}  // namespace unbound
