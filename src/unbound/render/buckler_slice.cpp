#include "src/unbound/render/buckler_slice.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>

namespace unbound::render {

namespace {

using Point = std::array<double, 2>;

constexpr double k_same_point_mm = 1e-9;

/// \brief The angles of one half circle's vertices: `arc_segments + 1` evenly spaced from
///   `from` to `from + pi`, plus every angle of `extra` strictly inside that range, ascending.
std::vector<double> halfCircleAngles(double from, int arc_segments,
                                     std::array<double, 2> const& extra) {
    std::vector<double> angles;
    for (int i = 0; i <= arc_segments; ++i) {
        angles.push_back(from + (std::numbers::pi * static_cast<double>(i) / arc_segments));
    }
    for (double const angle : extra) {
        if (angle > from && angle < from + std::numbers::pi) angles.push_back(angle);
    }
    std::ranges::sort(angles);
    return angles;
}

/// \brief `angle` wrapped into [0, 2 pi).
double wrapAngle(double angle) {
    double const wrapped = std::fmod(angle, 2.0 * std::numbers::pi);
    return wrapped < 0.0 ? wrapped + (2.0 * std::numbers::pi) : wrapped;
}

/// \brief `polygon` clipped to `{p : side(p) >= 0}` (Sutherland-Hodgman), `side` affine; each
///   crossing point is passed through `on_boundary` so it lies on the boundary exactly.
template <typename Side, typename OnBoundary>
std::vector<Point> clipHalfPlane(std::vector<Point> const& polygon, Side side,
                                 OnBoundary on_boundary) {
    std::vector<Point> out;
    std::size_t const n = polygon.size();
    for (std::size_t i = 0; i < n; ++i) {
        Point const& p = polygon[i];
        Point const& q = polygon[(i + 1) % n];
        double const sp = side(p);
        double const sq = side(q);
        if (sp >= 0.0) out.push_back(p);
        if ((sp >= 0.0) != (sq >= 0.0)) {
            double const t = sp / (sp - sq);
            out.push_back(
                on_boundary(Point{p[0] + (t * (q[0] - p[0])), p[1] + (t * (q[1] - p[1]))}));
        }
    }
    return out;
}

/// \brief `polygon` without cyclically consecutive vertices k_same_point_mm or less apart.
std::vector<Point> withoutRepeats(std::vector<Point> const& polygon) {
    std::vector<Point> out;
    for (Point const& p : polygon) {
        if (out.empty() ||
            std::hypot(p[0] - out.back()[0], p[1] - out.back()[1]) > k_same_point_mm) {
            out.push_back(p);
        }
    }
    while (out.size() > 1 && std::hypot(out.front()[0] - out.back()[0],
                                        out.front()[1] - out.back()[1]) <= k_same_point_mm) {
        out.pop_back();
    }
    return out;
}

/// \brief Twice the signed area of `polygon` (shoelace), positive counter-clockwise.
double doubleArea(std::vector<Point> const& polygon) {
    double sum = 0.0;
    std::size_t const n = polygon.size();
    for (std::size_t i = 0; i < n; ++i) {
        Point const& p = polygon[i];
        Point const& q = polygon[(i + 1) % n];
        sum += (p[0] * q[1]) - (q[0] * p[1]);
    }
    return sum;
}

}  // namespace

std::vector<std::array<double, 2>> bucklerSliceHalfStadium(double centre_s_mm, double centre_z_mm,
                                                           double core_half_mm, double radius_mm,
                                                           double cut_s, double cut_z,
                                                           double min_z_mm, int arc_segments) {
    double const cut_length = std::hypot(cut_s, cut_z);
    if (cut_length < 1e-6) return {};
    double const ns = cut_s / cut_length;
    double const nz = cut_z / cut_length;
    double const farthest = wrapAngle(std::atan2(nz, ns));
    std::array<double, 2> const extra{farthest, wrapAngle(farthest + std::numbers::pi)};

    std::vector<Point> stadium;
    for (double const angle : halfCircleAngles(0.0, arc_segments, extra)) {
        stadium.push_back({centre_s_mm + (radius_mm * std::cos(angle)),
                           centre_z_mm + core_half_mm + (radius_mm * std::sin(angle))});
    }
    for (double const angle : halfCircleAngles(std::numbers::pi, arc_segments, extra)) {
        stadium.push_back({centre_s_mm + (radius_mm * std::cos(angle)),
                           centre_z_mm - core_half_mm + (radius_mm * std::sin(angle))});
    }
    stadium = withoutRepeats(stadium);

    auto const cut_side = [&](Point const& p) {
        return ((p[0] - centre_s_mm) * ns) + ((p[1] - centre_z_mm) * nz);
    };
    std::vector<Point> half = clipHalfPlane(stadium, cut_side, [&](Point const& p) {
        double const off = cut_side(p);
        return Point{p[0] - (off * ns), p[1] - (off * nz)};
    });
    half = clipHalfPlane(
        half, [&](Point const& p) { return p[1] - min_z_mm; },
        [&](Point const& p) { return Point{p[0], min_z_mm}; });
    half = withoutRepeats(half);
    if (half.size() < 3 || !(doubleArea(half) > 0.0)) return {};
    return half;
}

}  // namespace unbound::render
