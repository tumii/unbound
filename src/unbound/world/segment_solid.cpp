/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/segment_solid.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numbers>
#include <span>
#include <utility>
#include <vector>

#include "src/unbound/world/pipe_bend.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/structure_bounds.hpp"
#include "src/unbound/world/structure_contains.hpp"
#include "src/unbound/world/structure_frame.hpp"
#include "src/unbound/world/structure_grid.hpp"
#include "src/unbound/world/volume_sample.hpp"
#include "unbound/common/units.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {

namespace {

/// \brief Width in mm below which a bisected root bracket is accepted.
constexpr double k_root_tolerance_mm = 1e-4;

/// \brief How far the segment's query box is grown on each face for the broad phases, in mm.
constexpr double k_query_grow_mm = 1.0;

/// \brief Most bisection steps of one bracket; far more than any tolerance needs.
constexpr int k_max_bisections = 200;

/// \brief A polynomial in t of degree at most 4: c[k] is the coefficient of t^k.
struct Poly {
    std::array<double, 5> c{};
};

/// \brief The polynomial c0 + c1 t.
Poly linear(double c0, double c1) {
    Poly p;
    p.c[0] = c0;
    p.c[1] = c1;
    return p;
}

/// \brief The sum of `a` and `b`.
Poly add(Poly const& a, Poly const& b) {
    Poly r;
    for (std::size_t k = 0; k < r.c.size(); ++k) r.c[k] = a.c[k] + b.c[k];
    return r;
}

/// \brief `a` times the scalar `s`.
Poly scale(Poly const& a, double s) {
    Poly r;
    for (std::size_t k = 0; k < r.c.size(); ++k) r.c[k] = a.c[k] * s;
    return r;
}

/// \brief `a` plus the constant `s`.
Poly shift(Poly const& a, double s) {
    Poly r = a;
    r.c[0] += s;
    return r;
}

/// \brief The product of `a` and `b`, truncated to degree 4.
/// \pre deg(a) + deg(b) <= 4 for an exact product.
Poly mul(Poly const& a, Poly const& b) {
    Poly r;
    for (std::size_t i = 0; i < a.c.size(); ++i) {
        for (std::size_t j = 0; i + j < r.c.size(); ++j) r.c[i + j] += a.c[i] * b.c[j];
    }
    return r;
}

/// \brief The value of `p` at `t` (Horner).
double eval(Poly const& p, double t) {
    double v = 0.0;
    for (std::size_t k = p.c.size(); k-- > 0;) v = v * t + p.c[k];
    return v;
}

/// \brief The index of the highest non-zero coefficient of `p`, or -1 when every one is zero.
int degreeOf(Poly const& p) {
    for (int k = static_cast<int>(p.c.size()) - 1; k >= 0; --k) {
        if (p.c[static_cast<std::size_t>(k)] != 0.0) return k;
    }
    return -1;
}

/// \brief The derivative of `p`.
Poly derivative(Poly const& p) {
    Poly r;
    for (std::size_t k = 1; k < p.c.size(); ++k) r.c[k - 1] = p.c[k] * static_cast<double>(k);
    return r;
}

/// \brief Whether `a` and `b` have strictly opposite signs.
bool oppositeSigns(double a, double b) { return (a < 0.0 && b > 0.0) || (a > 0.0 && b < 0.0); }

/// \brief Appends every real root of `p` strictly inside (lo, hi), together with every critical
///   point of `p` and of its derivatives there, to `*out`.
/// \detail The critical points split (lo, hi) into brackets on which `p` is monotone; each
///   bracket whose ends have opposite signs holds exactly one simple root, bisected until it is
///   at most `tol` wide. A root where `p` only touches zero is a critical point, so it is kept
///   too. A zero polynomial or a constant adds nothing.
void polyRoots(Poly const& p, double lo, double hi, double tol, std::vector<double>* out) {
    int const degree = degreeOf(p);
    if (degree <= 0) return;
    if (degree == 1) {
        double const t = -p.c[0] / p.c[1];
        if (t > lo && t < hi) out->push_back(t);
        return;
    }
    std::vector<double> critical;
    polyRoots(derivative(p), lo, hi, tol, &critical);
    std::sort(critical.begin(), critical.end());
    critical.push_back(hi);
    double a = lo;
    double fa = eval(p, lo);
    for (double const b : critical) {
        double const fb = eval(p, b);
        if (oppositeSigns(fa, fb)) {
            double x0 = a;
            double x1 = b;
            double f0 = fa;
            for (int i = 0; i < k_max_bisections && x1 - x0 > tol; ++i) {
                double const m = 0.5 * (x0 + x1);
                double const fm = eval(p, m);
                if (fm == 0.0) {
                    x0 = m;
                    x1 = m;
                    break;
                }
                if (oppositeSigns(f0, fm)) {
                    x1 = m;
                } else {
                    x0 = m;
                    f0 = fm;
                }
            }
            out->push_back(0.5 * (x0 + x1));
        }
        a = b;
        fa = fb;
    }
    critical.pop_back();
    out->insert(out->end(), critical.begin(), critical.end());
}

/// \brief A segment as three coordinate polynomials p + t d in some frame.
struct Line {
    Poly x;
    Poly y;
    Poly z;
};

/// \brief The line from `a` to `b` (t = 0 at a, t = 1 at b).
Line lineThrough(Vec3<double> const& a, Vec3<double> const& b) {
    return {linear(a.x, b.x - a.x), linear(a.y, b.y - a.y), linear(a.z, b.z - a.z)};
}

/// \brief The point of the segment from `a` to `b` at parameter `t`.
Vec3<double> pointAt(Vec3<double> const& a, Vec3<double> const& b, double t) {
    return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t};
}

/// \brief A sorted list of disjoint parameter intervals [first, second].
using Intervals = std::vector<std::pair<double, double>>;

/// \brief Appends to `*out` the inside pieces of [lo, hi] split at `cuts`, merging touching ones.
/// \detail `cuts` is sorted and deduplicated together with lo and hi (only values inside the
///   range kept); each piece is decided by `inside` at its midpoint.
template <typename Inside>
void appendInsidePieces(std::vector<double>* cuts, double lo, double hi, Inside const& inside,
                        Intervals* out) {
    cuts->push_back(lo);
    cuts->push_back(hi);
    std::erase_if(*cuts, [&](double t) { return !(t >= lo && t <= hi); });
    std::sort(cuts->begin(), cuts->end());
    cuts->erase(std::unique(cuts->begin(), cuts->end()), cuts->end());
    for (std::size_t i = 0; i + 1 < cuts->size(); ++i) {
        double const t0 = (*cuts)[i];
        double const t1 = (*cuts)[i + 1];
        if (!inside(0.5 * (t0 + t1))) continue;
        if (!out->empty() && out->back().second >= t0) {
            out->back().second = std::max(out->back().second, t1);
        } else {
            out->emplace_back(t0, t1);
        }
    }
}

/// \brief Appends the t in (0, 1) where `v0 + t dv` equals a whole multiple of `cell`.
void appendLatticeCuts(double v0, double dv, double cell, std::vector<double>* cuts) {
    if (dv == 0.0) return;
    double const lo = std::min(v0, v0 + dv);
    double const hi = std::max(v0, v0 + dv);
    for (double k = std::ceil(lo / cell); k * cell <= hi; k += 1.0) {
        double const t = (k * cell - v0) / dv;
        if (t > 0.0 && t < 1.0) cuts->push_back(t);
    }
}

using PlanBox = RegionPlanBox;

/// \brief The plan bounding box of `region`'s footprint.
PlanBox regionPlanBox(GameMap const& map, Region const& region) {
    switch (region.shape) {
        case RegionShape::k_circle:
            return {region.center_x_mm - region.radius_mm, region.center_y_mm - region.radius_mm,
                    region.center_x_mm + region.radius_mm, region.center_y_mm + region.radius_mm};
        case RegionShape::k_wall: {
            double const w = region.half_width_mm;
            return {
                std::min(region.ax_mm, region.bx_mm) - w, std::min(region.ay_mm, region.by_mm) - w,
                std::max(region.ax_mm, region.bx_mm) + w, std::max(region.ay_mm, region.by_mm) + w};
        }
        case RegionShape::k_polygon: {
            PlanBox box{
                std::numeric_limits<double>::infinity(), std::numeric_limits<double>::infinity(),
                -std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity()};
            for (std::uint32_t i = 0; i < region.point_count; ++i) {
                RegionPoint const& p = map.region_points[region.first_point + i];
                box.min_x = std::min(box.min_x, p.x_mm);
                box.min_y = std::min(box.min_y, p.y_mm);
                box.max_x = std::max(box.max_x, p.x_mm);
                box.max_y = std::max(box.max_y, p.y_mm);
            }
            return box;
        }
    }
    return {};
}

/// \brief Appends the t in (0, 1) where the plan projection of `line` crosses the boundary of
///   `region`'s footprint (or a supporting line or circle of it).
void appendRegionPlanCuts(GameMap const& map, Region const& region, Line const& line, double tol,
                          std::vector<double>* cuts) {
    auto const circle = [&](double cx, double cy, double r) {
        Poly const dx = shift(line.x, -cx);
        Poly const dy = shift(line.y, -cy);
        polyRoots(shift(add(mul(dx, dx), mul(dy, dy)), -r * r), 0.0, 1.0, tol, cuts);
    };
    auto const across = [&](double ax, double ay, double bx, double by) {
        Poly const f = add(scale(shift(line.y, -ay), bx - ax), scale(shift(line.x, -ax), ay - by));
        polyRoots(f, 0.0, 1.0, tol, cuts);
    };
    switch (region.shape) {
        case RegionShape::k_circle:
            circle(region.center_x_mm, region.center_y_mm, region.radius_mm);
            return;
        case RegionShape::k_wall: {
            double const ex = region.bx_mm - region.ax_mm;
            double const ey = region.by_mm - region.ay_mm;
            double const len = std::hypot(ex, ey);
            double const w = region.half_width_mm;
            if (len > 0.0) {
                double const ux = ex / len;
                double const uy = ey / len;
                Poly const along_a = add(scale(shift(line.x, -region.ax_mm), ux),
                                         scale(shift(line.y, -region.ay_mm), uy));
                Poly const side = add(scale(shift(line.y, -region.ay_mm), ux),
                                      scale(shift(line.x, -region.ax_mm), -uy));
                polyRoots(shift(side, -w), 0.0, 1.0, tol, cuts);
                polyRoots(shift(side, w), 0.0, 1.0, tol, cuts);
                polyRoots(along_a, 0.0, 1.0, tol, cuts);
                polyRoots(shift(along_a, -len), 0.0, 1.0, tol, cuts);
            }
            circle(region.ax_mm, region.ay_mm, w);
            circle(region.bx_mm, region.by_mm, w);
            return;
        }
        case RegionShape::k_polygon: {
            std::uint32_t const n = region.point_count;
            for (std::uint32_t i = 0; i < n; ++i) {
                RegionPoint const& p = map.region_points[region.first_point + i];
                RegionPoint const& q = map.region_points[region.first_point + (i + 1) % n];
                across(p.x_mm, p.y_mm, q.x_mm, q.y_mm);
            }
            return;
        }
    }
}

/// \brief The total parameter length of `intervals`.
double measure(Intervals const& intervals) {
    double sum = 0.0;
    for (auto const& [t0, t1] : intervals) sum += t1 - t0;
    return sum;
}

/// \brief The inside intervals of the segment against the terrain and region columns.
/// \detail Plan cuts (lattice lines, both diagonal families, the footprint boundaries of every
///   region whose plan box meets the segment's) split it into pieces on which every layer height
///   is linear in t; inside a piece the z crossings of every layer, k_layer_offset and k_z_span
///   bound are its remaining boundaries. `region_boxes` is empty (each region's box is derived
///   here) or regionPlanBoxes(map). The pieces are visited in t order, so the measure only grows:
///   once it times `length` reaches `stop_at_mm` the intervals so far are returned.
Intervals columnIntervals(GameMap const& map, std::span<RegionPlanBox const> region_boxes,
                          Vec3<double> const& a, Vec3<double> const& b, double tol, double length,
                          double stop_at_mm) {
    Line const line = lineThrough(a, b);
    std::vector<double> plan_cuts;
    double const cell = map.cell_size_m * 1000.0;
    double const xg0 = a.x + map.width_m * 1000.0 / 2.0;
    double const yg0 = a.y + map.depth_m * 1000.0 / 2.0;
    double const dx = b.x - a.x;
    double const dy = b.y - a.y;
    if (cell > 0.0) {
        appendLatticeCuts(xg0, dx, cell, &plan_cuts);
        appendLatticeCuts(yg0, dy, cell, &plan_cuts);
        appendLatticeCuts(xg0 - yg0, dx - dy, cell, &plan_cuts);
        appendLatticeCuts(xg0 + yg0, dx + dy, cell, &plan_cuts);
    }

    PlanBox const query{std::min(a.x, b.x) - k_query_grow_mm, std::min(a.y, b.y) - k_query_grow_mm,
                        std::max(a.x, b.x) + k_query_grow_mm, std::max(a.y, b.y) + k_query_grow_mm};
    std::vector<std::size_t> regions;
    for (std::size_t i = 0; i < map.regions.size(); ++i) {
        PlanBox const box =
            region_boxes.empty() ? regionPlanBox(map, map.regions[i]) : region_boxes[i];
        if (box.max_x < query.min_x || box.min_x > query.max_x || box.max_y < query.min_y ||
            box.min_y > query.max_y) {
            continue;
        }
        regions.push_back(i);
        appendRegionPlanCuts(map, map.regions[i], line, tol, &plan_cuts);
    }

    plan_cuts.push_back(0.0);
    plan_cuts.push_back(1.0);
    std::sort(plan_cuts.begin(), plan_cuts.end());
    plan_cuts.erase(std::unique(plan_cuts.begin(), plan_cuts.end()), plan_cuts.end());

    auto const solid = [&](double t) {
        Vec3<double> const p = pointAt(a, b, t);
        return pointInSolidColumn(map, p.x * mm, p.y * mm, p.z * mm);
    };

    Intervals out;
    std::vector<double> h0(map.layers.size());
    std::vector<double> h1(map.layers.size());
    std::vector<double> cuts;
    for (std::size_t i = 0; i + 1 < plan_cuts.size(); ++i) {
        double const t0 = plan_cuts[i];
        double const t1 = plan_cuts[i + 1];
        Vec3<double> const p0 = pointAt(a, b, t0);
        Vec3<double> const p1 = pointAt(a, b, t1);
        for (std::size_t l = 0; l < map.layers.size(); ++l) {
            h0[l] = layerSurfaceAt(map, l, p0.x * mm, p0.y * mm).height_mm.numerical_value_in(mm);
            h1[l] = layerSurfaceAt(map, l, p1.x * mm, p1.y * mm).height_mm.numerical_value_in(mm);
        }
        auto const height = [&](std::size_t l, double offset) {
            double const slope = (h1[l] - h0[l]) / (t1 - t0);
            return linear(h0[l] - slope * t0 + offset, slope);
        };
        cuts.clear();
        for (std::size_t l = 0; l < map.layers.size(); ++l) {
            polyRoots(add(line.z, scale(height(l, 0.0), -1.0)), t0, t1, tol, &cuts);
        }
        for (std::size_t const r : regions) {
            Region const& region = map.regions[r];
            if (region.extent == RegionExtent::k_layer_offset &&
                region.base_layer < map.layers.size()) {
                polyRoots(add(line.z, scale(height(region.base_layer, region.z_min_mm), -1.0)), t0,
                          t1, tol, &cuts);
                polyRoots(add(line.z, scale(height(region.base_layer, region.z_max_mm), -1.0)), t0,
                          t1, tol, &cuts);
            } else if (region.extent == RegionExtent::k_z_span) {
                polyRoots(shift(line.z, -region.z_min_mm), t0, t1, tol, &cuts);
                polyRoots(shift(line.z, -region.z_max_mm), t0, t1, tol, &cuts);
            }
        }
        appendInsidePieces(&cuts, t0, t1, solid, &out);
        if (measure(out) * length >= stop_at_mm) return out;
    }
    return out;
}

/// \brief Appends the t in (0, 1) where the local line `l` crosses a plane of the convex hull
///   of `s`'s corners (box or wedge).
/// \detail Every non-degenerate triple of each face's corners gives a plane; a quad face so
///   gives up to four (the same plane when the face is flat).
void appendHullCuts(StructurePrimitive const& s, Line const& l, double tol,
                    std::vector<double>* cuts) {
    static constexpr std::array<std::array<int, 4>, 6> k_box_faces{
        {{0, 1, 2, 3}, {4, 5, 6, 7}, {0, 1, 5, 4}, {1, 2, 6, 5}, {2, 3, 7, 6}, {3, 0, 4, 7}}};
    static constexpr std::array<std::array<int, 4>, 5> k_wedge_faces{
        {{0, 1, 2, 3}, {1, 2, 5, 4}, {0, 3, 5, 4}, {0, 1, 4, -1}, {3, 2, 5, -1}}};
    StructureCorners const corners = structureCorners(s);
    auto const plane = [&](Vec3<double> const& p0, Vec3<double> const& p1, Vec3<double> const& p2) {
        Vec3<double> const u = p1 - p0;
        Vec3<double> const v = p2 - p0;
        Vec3<double> const n{u.y * v.z - u.z * v.y, u.z * v.x - u.x * v.z, u.x * v.y - u.y * v.x};
        if (n.x == 0.0 && n.y == 0.0 && n.z == 0.0) return;
        Poly const f = add(add(scale(shift(l.x, -p0.x), n.x), scale(shift(l.y, -p0.y), n.y)),
                           scale(shift(l.z, -p0.z), n.z));
        polyRoots(f, 0.0, 1.0, tol, cuts);
    };
    auto const face = [&](std::array<int, 4> const& f) {
        auto const at = [&](int i) {
            return corners.points[static_cast<std::size_t>(f[static_cast<std::size_t>(i)])];
        };
        if (f[3] < 0) {
            plane(at(0), at(1), at(2));
            return;
        }
        plane(at(0), at(1), at(2));
        plane(at(0), at(1), at(3));
        plane(at(0), at(2), at(3));
        plane(at(1), at(2), at(3));
    };
    if (s.kind == StructureKind::k_box) {
        for (auto const& f : k_box_faces) face(f);
    } else {
        for (auto const& f : k_wedge_faces) face(f);
    }
}

/// \brief The shell radii (inner, outer) of an arc or bend cross-section, as structureContains
///   reads them.
std::pair<double, double> shellRadii(StructurePrimitive const& s) {
    double const thickness = std::max(0.0, s.thickness_mm);
    double const r_lo = s.arc_concave ? s.radius_mm : std::max(0.0, s.radius_mm - thickness);
    double const r_hi = s.arc_concave ? s.radius_mm + thickness : s.radius_mm;
    return {r_lo, r_hi};
}

/// \brief The sum of the squares of two polynomials.
Poly sumSquares(Poly const& u, Poly const& v) { return add(mul(u, u), mul(v, v)); }

/// \brief Appends the t in (0, 1) where the segment from `a` to `b` may cross the boundary of
///   structure `s`.
void appendStructureCuts(StructurePrimitive const& s, Vec3<double> const& a, Vec3<double> const& b,
                         double tol, std::vector<double>* cuts) {
    auto const roots = [&](Poly const& f) { polyRoots(f, 0.0, 1.0, tol, cuts); };
    switch (s.kind) {
        case StructureKind::k_box:
        case StructureKind::k_wedge: {
            appendHullCuts(s, lineThrough(structureLocalPoint(s, a), structureLocalPoint(s, b)),
                           tol, cuts);
            return;
        }
        case StructureKind::k_sphere: {
            Line const l = lineThrough(a, b);
            Poly const dx = shift(l.x, -s.center_x_mm);
            Poly const dy = shift(l.y, -s.center_y_mm);
            Poly const dz = shift(l.z, -s.center_z_mm);
            roots(shift(add(sumSquares(dx, dy), mul(dz, dz)), -s.radius_mm * s.radius_mm));
            return;
        }
        case StructureKind::k_capsule: {
            Line const l = lineThrough(structureLocalPoint(s, a), structureLocalPoint(s, b));
            double const r2 = s.radius_mm * s.radius_mm;
            Poly const radial = sumSquares(l.x, l.y);
            roots(shift(radial, -r2));
            for (double const end : {s.half_z_mm, -s.half_z_mm}) {
                Poly const dz = shift(l.z, -end);
                roots(dz);
                roots(shift(add(radial, mul(dz, dz)), -r2));
            }
            return;
        }
        case StructureKind::k_frustum: {
            Line const l = lineThrough(a, b);
            Poly const dx = shift(l.x, -s.center_x_mm);
            Poly const dy = shift(l.y, -s.center_y_mm);
            Poly const dz = shift(l.z, -s.center_z_mm);
            roots(shift(dz, -s.half_z_mm));
            roots(shift(dz, s.half_z_mm));
            Poly radius = linear(s.radius_mm, 0.0);
            if (s.half_z_mm > 0.0) {
                double const k = (s.top_radius_mm - s.radius_mm) / (2.0 * s.half_z_mm);
                radius = shift(scale(shift(dz, s.half_z_mm), k), s.radius_mm);
            }
            roots(add(sumSquares(dx, dy), scale(mul(radius, radius), -1.0)));
            return;
        }
        case StructureKind::k_arc: {
            Line const l = lineThrough(structureLocalPoint(s, a), structureLocalPoint(s, b));
            Poly const zp = add(l.z, scale(l.y, -s.slope));
            auto const [r_lo, r_hi] = shellRadii(s);
            Poly const radial = sumSquares(l.x, zp);
            roots(shift(radial, -r_lo * r_lo));
            roots(shift(radial, -r_hi * r_hi));
            roots(shift(l.y, -0.5 * s.length_mm));
            roots(shift(l.y, 0.5 * s.length_mm));
            if (s.sweep_rad >= 2.0 * std::numbers::pi) return;
            double const r_mid = 0.5 * (r_lo + r_hi);
            double const r_lip = 0.5 * (r_hi - r_lo);
            for (double const end : {s.sweep_start_rad, s.sweep_start_rad + s.sweep_rad}) {
                roots(add(scale(l.x, std::cos(end)), scale(zp, std::sin(end))));
                if (s.arc_edge != ArcEdge::k_rounded) continue;
                Poly const dx = shift(l.x, -r_mid * std::sin(end));
                Poly const dz = shift(zp, r_mid * std::cos(end));
                roots(shift(sumSquares(dx, dz), -r_lip * r_lip));
            }
            return;
        }
        case StructureKind::k_bend: {
            Line const l = lineThrough(a, b);
            Poly const px = shift(l.x, -s.center_x_mm);
            Poly const py = shift(l.y, -s.center_y_mm);
            Poly const pz = shift(l.z, -s.center_z_mm);
            Poly const q = sumSquares(px, py);
            for (double const phi : {0.0, s.bend_rad}) {
                double const ux = std::cos(s.yaw_rad + phi);
                double const uy = std::sin(s.yaw_rad + phi);
                roots(add(scale(py, ux), scale(px, -uy)));
            }
            auto const circle = [&](double cs, double cz, double rho) {
                double const r = s.bend_radius_mm + cs;
                Poly const dz = shift(pz, -cz);
                Poly const w = mul(dz, dz);
                if (r != 0.0) {
                    Poly const g = shift(add(q, w), r * r - rho * rho);
                    roots(add(mul(g, g), scale(q, -4.0 * r * r)));
                } else {
                    roots(shift(add(q, w), -rho * rho));
                }
            };
            auto const [r_lo, r_hi] = shellRadii(s);
            circle(0.0, 0.0, r_lo);
            circle(0.0, 0.0, r_hi);
            double const r_mid = 0.5 * (r_lo + r_hi);
            double const r_lip = 0.5 * (r_hi - r_lo);
            for (double const end : {s.sweep_start_rad, s.sweep_start_rad + s.sweep_rad}) {
                if (!bendSweepEndFaced(s, end)) continue;
                if (s.arc_edge == ArcEdge::k_rounded) {
                    circle(r_mid * std::sin(end), -r_mid * std::cos(end), r_lip);
                }
                double const c = std::cos(end);
                if (std::abs(c) < 1e-9) {
                    roots(pz);
                } else {
                    Poly const line_z = shift(scale(pz, -std::sin(end)), s.bend_radius_mm * c);
                    roots(add(scale(q, c * c), scale(mul(line_z, line_z), -1.0)));
                }
            }
            return;
        }
    }
}

/// \brief The indices of the structures the segment from `a` to `b` may meet.
std::vector<std::uint32_t> structureCandidates(GameMap const& map, Vec3<double> const& a,
                                               Vec3<double> const& b) {
    Vec3<double> const d = b - a;
    std::vector<std::uint32_t> out;
    if (structureGridCovers(map.structure_grid, map.structures.size())) {
        StructureBox const query{
            {std::min(a.x, b.x) - k_query_grow_mm, std::min(a.y, b.y) - k_query_grow_mm,
             std::min(a.z, b.z) - k_query_grow_mm},
            {std::max(a.x, b.x) + k_query_grow_mm, std::max(a.y, b.y) + k_query_grow_mm,
             std::max(a.z, b.z) + k_query_grow_mm}};
        structureGridCandidates(map.structure_grid, query, &out);
        std::erase_if(out, [&](std::uint32_t i) {
            return !segmentMeetsBox(map.structure_grid.boxes[i], a, d, 1.0);
        });
        return out;
    }
    for (std::size_t i = 0; i < map.structures.size(); ++i) {
        StructureBounds const bounds = structureBounds(map.structures[i]);
        if (segmentMeetsBox({bounds.min_mm, bounds.max_mm}, a, d, 1.0)) {
            out.push_back(static_cast<std::uint32_t>(i));
        }
    }
    return out;
}

/// \brief Merges `add_in` into the sorted disjoint `*into`.
void unite(Intervals* into, Intervals const& add_in) {
    Intervals all = *into;
    all.insert(all.end(), add_in.begin(), add_in.end());
    std::sort(all.begin(), all.end());
    into->clear();
    for (auto const& iv : all) {
        if (!into->empty() && into->back().second >= iv.first) {
            into->back().second = std::max(into->back().second, iv.second);
        } else {
            into->push_back(iv);
        }
    }
}

}  // namespace

std::vector<RegionPlanBox> regionPlanBoxes(GameMap const& map) {
    std::vector<RegionPlanBox> boxes;
    boxes.reserve(map.regions.size());
    for (Region const& region : map.regions) boxes.push_back(regionPlanBox(map, region));
    return boxes;
}

double segmentSolidLength(GameMap const& map, Vec3<double> const& a_mm, Vec3<double> const& b_mm,
                          double stop_at_mm) {
    return segmentSolidLength(map, std::span<RegionPlanBox const>{}, a_mm, b_mm, stop_at_mm);
}

double segmentSolidLength(GameMap const& map, std::span<RegionPlanBox const> region_boxes,
                          Vec3<double> const& a_mm, Vec3<double> const& b_mm, double stop_at_mm) {
    Vec3<double> const d = b_mm - a_mm;
    double const length = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
    if (length == 0.0) return 0.0;
    double const tol = k_root_tolerance_mm / length;

    Intervals solid = columnIntervals(map, region_boxes, a_mm, b_mm, tol, length, stop_at_mm);
    if (measure(solid) * length >= stop_at_mm) return measure(solid) * length;

    std::vector<double> cuts;
    Intervals inside;
    for (std::uint32_t const index : structureCandidates(map, a_mm, b_mm)) {
        StructurePrimitive const& s = map.structures[index];
        cuts.clear();
        inside.clear();
        appendStructureCuts(s, a_mm, b_mm, tol, &cuts);
        appendInsidePieces(
            &cuts, 0.0, 1.0,
            [&](double t) { return structureContainsPoint(s, pointAt(a_mm, b_mm, t)); }, &inside);
        if (inside.empty()) continue;
        unite(&solid, inside);
        if (measure(solid) * length >= stop_at_mm) break;
    }
    return measure(solid) * length;
}

}  // namespace unbound
