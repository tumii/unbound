#include "src/unbound/world/structure_section.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <optional>
#include <utility>
#include <vector>

#include "src/unbound/world/structure_frame.hpp"
#include "unbound/common/vec3.hpp"

namespace unbound {

std::optional<ColumnSpan> structureColumnSpan(StructurePrimitive const& s, double x_mm,
                                              double y_mm) {
    // ISSUE 26-11-21-02 Box and wedge face table lives in two places
    static constexpr std::array<std::array<int, 4>, 6> k_box_faces{
        {{0, 3, 2, 1}, {4, 5, 6, 7}, {0, 1, 5, 4}, {1, 2, 6, 5}, {2, 3, 7, 6}, {3, 0, 4, 7}}};
    static constexpr std::array<std::array<int, 4>, 5> k_wedge_faces{
        {{0, 3, 2, 1}, {1, 2, 5, 4}, {0, 4, 5, 3}, {0, 1, 4, -1}, {2, 3, 5, -1}}};
    if (s.kind != StructureKind::k_box && s.kind != StructureKind::k_wedge) return std::nullopt;
    bool const box = s.kind == StructureKind::k_box;
    StructureCorners const c = structureCorners(s);
    StructureAxes const axes = structureAxes(s);
    Vec3<double> const base = structureLocalPoint(s, Vec3<double>{x_mm, y_mm, 0.0});
    Vec3<double> const up{axes.x.z, axes.y.z, axes.z.z};
    double bottom = -std::numeric_limits<double>::infinity();
    double top = std::numeric_limits<double>::infinity();
    std::size_t const n = box ? k_box_faces.size() : k_wedge_faces.size();
    for (std::size_t f = 0; f < n; ++f) {
        std::array<int, 4> const& idx = box ? k_box_faces[f] : k_wedge_faces[f];
        Vec3<double> const& p0 = c.points[static_cast<std::size_t>(idx[0])];
        Vec3<double> const& p1 = c.points[static_cast<std::size_t>(idx[1])];
        Vec3<double> const& p2 = c.points[static_cast<std::size_t>(idx[2])];
        Vec3<double> const raw = cross(p1 - p0, p2 - p0);
        Vec3<double> const normal = raw / std::sqrt(dot(raw, raw));
        double const room = dot(normal, p0) - dot(normal, base);
        double const rate = dot(normal, up);
        if (std::abs(rate) < 1e-12) {
            if (room < 0.0) return std::nullopt;
            continue;
        }
        double const z = room / rate;
        if (rate > 0.0) {
            top = std::min(top, z);
        } else {
            bottom = std::max(bottom, z);
        }
    }
    if (top < bottom) return std::nullopt;
    return ColumnSpan{bottom, top};
}

std::vector<std::pair<double, double>> structureSlicePoints(Slice const& slice,
                                                            StructurePrimitive const& s) {
    static constexpr std::array<std::array<int, 2>, 12> k_box_edges{{{0, 1},
                                                                     {1, 2},
                                                                     {2, 3},
                                                                     {3, 0},
                                                                     {4, 5},
                                                                     {5, 6},
                                                                     {6, 7},
                                                                     {7, 4},
                                                                     {0, 4},
                                                                     {1, 5},
                                                                     {2, 6},
                                                                     {3, 7}}};
    static constexpr std::array<std::array<int, 2>, 9> k_wedge_edges{
        {{0, 1}, {1, 2}, {2, 3}, {3, 0}, {1, 4}, {2, 5}, {4, 5}, {0, 4}, {3, 5}}};
    std::vector<std::pair<double, double>> points;
    if (s.kind != StructureKind::k_box && s.kind != StructureKind::k_wedge) return points;
    StructureCorners const c = structureCorners(s);
    std::array<Vec3<double>, 8> world{};
    for (std::size_t k = 0; k < c.count; ++k) world[k] = structureWorldPoint(s, c.points[k]);
    auto const side_of = [&](Vec3<double> const& q) {
        return (q.x - slice.origin.x) * slice.direction.y -
               (q.y - slice.origin.y) * slice.direction.x;
    };
    auto const coordinate = [&](Vec3<double> const& q) {
        return (q.x - slice.origin.x) * slice.direction.x +
               (q.y - slice.origin.y) * slice.direction.y;
    };
    auto const cut = [&](std::array<int, 2> const& edge) {
        Vec3<double> const& a = world[static_cast<std::size_t>(edge[0])];
        Vec3<double> const& b = world[static_cast<std::size_t>(edge[1])];
        double const fa = side_of(a);
        double const fb = side_of(b);
        if ((fa > 0.0 && fb > 0.0) || (fa < 0.0 && fb < 0.0)) return;
        if (fa == fb) {
            points.emplace_back(coordinate(a), a.z);
            points.emplace_back(coordinate(b), b.z);
            return;
        }
        Vec3<double> const q = a + (b - a) * (fa / (fa - fb));
        points.emplace_back(coordinate(q), q.z);
    };
    if (s.kind == StructureKind::k_box) {
        for (auto const& edge : k_box_edges) cut(edge);
    } else {
        for (auto const& edge : k_wedge_edges) cut(edge);
    }
    return points;
}

}  // namespace unbound
