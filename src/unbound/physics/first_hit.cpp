/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/first_hit.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/physics/collision.hpp"
#include "src/unbound/physics/solid_set.hpp"
#include "src/unbound/world/pipe_bend.hpp"
#include "src/unbound/world/structure_grid.hpp"
#include "src/unbound/world/structure_sphere.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {

namespace {

/// \brief How far past the body's radius the search aims, in mm: inside the touch tolerance, and
///   off the surface, where a point body's normal would be the overlap test's stand-in.
constexpr double k_aim_mm = 0.5 * k_first_hit_tolerance_mm;

/// \brief The radius at which the overlap test reports a distance from anywhere near a solid, in
///   mm.
constexpr double k_far_radius_mm = 1e7;

/// \brief How far past the reach of its bounding sphere a solid is still looked at, in mm.
constexpr double k_bound_margin_mm = 1.0;

/// \brief Most Newton steps toward one convex solid; far more than any path needs.
constexpr int k_max_newton_steps = 64;

/// \brief How the body lies to a solid at one pose.
struct Clearance {
    double distance_mm = 0.0;  ///< The body's axis from the solid; negative inside.
    Vec3<double> normal;
    Vec3<double> point_mm;
};

/// \brief `v` in mm as a length vector.
Vec3<Length> toLength(Vec3<double> const& v) { return {v.x * mm, v.y * mm, v.z * mm}; }

/// \brief The clearance of `body`'s axis at `t` when capsuleStructureOverlap with `radius_mm`
///   holds there, else nullopt.
std::optional<Clearance> clearanceWithin(StructurePrimitive const& solid, MovingBody const& body,
                                         double t, double radius_mm) {
    Vec3<double> const bottom = body.bottom_mm + body.motion_mm * t;
    Vec3<double> const top{bottom.x, bottom.y, bottom.z + body.axis_mm};
    Clearance out;
    Length penetration = 0.0 * mm;
    Vec3<Length> contact{};
    if (!capsuleStructureOverlap(toLength(bottom), toLength(top), radius_mm * mm, solid,
                                 &out.normal, &penetration, &contact)) {
        return std::nullopt;
    }
    out.distance_mm = radius_mm - penetration.numerical_value_in(mm);
    out.point_mm = {contact.x.numerical_value_in(mm), contact.y.numerical_value_in(mm),
                    contact.z.numerical_value_in(mm)};
    return out;
}

/// \brief The hit at `t` when `body` touches `solid` there, else nullopt.
std::optional<FirstHit> touchAt(StructurePrimitive const& solid, MovingBody const& body, double t) {
    std::optional<Clearance> const near =
        clearanceWithin(solid, body, t, body.radius_mm + k_first_hit_tolerance_mm);
    if (!near) return std::nullopt;
    return FirstHit{t, near->normal, near->point_mm};
}

/// \brief The first touch at a t in [t_from, t_to] with a convex solid (every kind but arc and
///   bend).
/// \pre 0 <= t_from <= t_to; the body stays within k_far_radius_mm of the solid.
/// \detail The distance of a translating convex body from a convex solid is a convex function of
///   t, so its tangent at any t lies below it: a Newton step on the tangent never passes the first
///   touch, a rising tangent means there is none ahead, and neither is there when the tangent
///   stays clear up to t_to.
///   The step limit is not reached. With g the distance left to the aim and s the slope, convexity
///   gives g'/g + s'/s <= 1 from one step to the next, so |g s| falls to a quarter or less. A step
///   that stays in the path has |s| >= g, and g >= k_aim_mm while the body does not touch, so |g s|
///   stays between k_aim_mm^2 and the motion's squared length: about 36 steps at most for a motion
///   of 1 km. At the limit the pose reached is tested like any other.
std::optional<FirstHit> convexHit(StructurePrimitive const& solid, MovingBody const& body,
                                  double t_from, double t_to) {
    double const touch_mm = body.radius_mm + 2.0 * k_first_hit_tolerance_mm;
    double t = t_from;
    for (int step = 0; step < k_max_newton_steps; ++step) {
        std::optional<Clearance> const near = clearanceWithin(solid, body, t, k_far_radius_mm);
        if (!near) return std::nullopt;
        if (near->distance_mm <= touch_mm) {
            if (std::optional<FirstHit> const hit = touchAt(solid, body, t)) return hit;
        }
        double const slope = dot(near->normal, body.motion_mm);
        if (t >= t_to || slope >= 0.0) return std::nullopt;
        if (near->distance_mm + slope * (t_to - t) > touch_mm) return std::nullopt;
        t = std::min(t + (near->distance_mm - body.radius_mm - k_aim_mm) / -slope, t_to);
    }
    return touchAt(solid, body, t);
}

/// \brief How long after a pipe's section boundary the body is tested once more, in units of the
///   searched path.
constexpr double k_after_crossing = 1e-9;

/// \brief The polynomial c0 + c1 t.
struct Linear {
    double c0 = 0.0;
    double c1 = 0.0;
};

/// \brief The polynomial c0 + c1 t + c2 t^2.
struct Quadratic {
    double c0 = 0.0;
    double c1 = 0.0;
    double c2 = 0.0;
};

/// \brief A polynomial of degree at most N - 1: element k is the coefficient of t^k.
template <std::size_t N>
using Coefficients = std::array<double, N>;

/// \brief `p` plus the constant `k`.
Linear operator+(Linear p, double k) { return {p.c0 + k, p.c1}; }
/// \brief `p` minus the constant `k`.
Linear operator-(Linear p, double k) { return {p.c0 - k, p.c1}; }
/// \brief `p` times the constant `k`.
Linear operator*(Linear p, double k) { return {p.c0 * k, p.c1 * k}; }
/// \brief The sum of `p` and `q`.
Quadratic operator+(Quadratic p, Quadratic q) { return {p.c0 + q.c0, p.c1 + q.c1, p.c2 + q.c2}; }
/// \brief `p` minus `q`.
Quadratic operator-(Quadratic p, Quadratic q) { return {p.c0 - q.c0, p.c1 - q.c1, p.c2 - q.c2}; }
/// \brief `p` plus the constant `k`.
Quadratic operator+(Quadratic p, double k) { return {p.c0 + k, p.c1, p.c2}; }
/// \brief `p` minus the constant `k`.
Quadratic operator-(Quadratic p, double k) { return {p.c0 - k, p.c1, p.c2}; }
/// \brief `p` times the constant `k`.
Quadratic operator*(Quadratic p, double k) { return {p.c0 * k, p.c1 * k, p.c2 * k}; }

/// \brief The sum p * x + q * y.
Linear combine(Linear p, double x, Linear q, double y) {
    return {p.c0 * x + q.c0 * y, p.c1 * x + q.c1 * y};
}

/// \brief The square of `p`.
Quadratic square(Linear p) { return {p.c0 * p.c0, 2.0 * p.c0 * p.c1, p.c1 * p.c1}; }

/// \brief The few roots of one polynomial's derivative, on the stack.
struct FewRoots {
    std::array<double, 8> t{};
    std::size_t count = 0;

    double* begin() { return t.data(); }
    double* end() { return t.data() + count; }
};

/// \brief Appends `root` to `*out`.
/// \pre `out` has room: one polynomial has at most 6 turns and ends together.
void append(double root, FewRoots* out) { out->t[out->count++] = root; }

/// \brief Appends `root` to `*out`.
void append(double root, std::vector<double>* out) { out->push_back(root); }

/// \brief Appends `t` to `*out` when it lies in [0, 1].
template <typename Roots>
void addInside(double t, Roots* out) {
    if (t >= 0.0 && t <= 1.0) append(t, out);
}

/// \brief Appends `p`'s root in [0, 1] to `*out`; a constant has none.
template <typename Roots>
void addRoots(Linear p, Roots* out) {
    if (p.c1 != 0.0) addInside(-p.c0 / p.c1, out);
}

/// \brief Appends `p`'s real roots in [0, 1] to `*out`, at most three values.
/// \detail A discriminant negative by no more than rounding is a double root, at the vertex. With a
///   quadratic term lost in rounding the linear part's root is added too.
template <typename Roots>
void addRoots(Quadratic const& p, Roots* out) {
    if (std::abs(p.c2) <= 1e-14 * (std::abs(p.c1) + std::abs(p.c0))) {
        addRoots(Linear{p.c0, p.c1}, out);
        if (p.c2 == 0.0) return;
    }
    double const discriminant = p.c1 * p.c1 - 4.0 * p.c2 * p.c0;
    if (discriminant < 0.0) {
        if (discriminant > -1e-9 * p.c1 * p.c1) addInside(-0.5 * p.c1 / p.c2, out);
        return;
    }
    double const q = -0.5 * (p.c1 + std::copysign(std::sqrt(discriminant), p.c1));
    if (q != 0.0) addInside(p.c0 / q, out);
    addInside(q / p.c2, out);
}

/// \brief The value of `p` at `t` (Horner).
template <std::size_t N>
double valueAt(Coefficients<N> const& p, double t) {
    double v = 0.0;
    for (std::size_t k = N; k-- > 0;) v = v * t + p[k];
    return v;
}

/// \brief Appends the roots of `p` in [0, 1] to `*out`, at most one per value of `turns` and two
///   more.
/// \pre `turns` ascending, in [0, 1], and `p` monotone between neighbours.
/// \detail A bracket whose ends have opposite signs is bisected to rounding; an end where `p` is
///   exactly 0 is itself a root.
template <std::size_t N, typename Roots>
void addBracketedRoots(Coefficients<N> const& p, FewRoots turns, Roots* out) {
    double a = 0.0;
    double value_a = valueAt(p, a);
    if (value_a == 0.0) append(a, out);
    append(1.0, &turns);
    for (double const b : turns) {
        double const value_b = valueAt(p, b);
        if (value_b == 0.0) {
            append(b, out);
        } else if (value_a != 0.0 && (value_a < 0.0) != (value_b < 0.0)) {
            double lo = a;
            double hi = b;
            for (int step = 0; step < 60 && hi - lo > 1e-15; ++step) {
                double const mid = 0.5 * (lo + hi);
                ((valueAt(p, mid) < 0.0) == (value_a < 0.0) ? lo : hi) = mid;
            }
            append(0.5 * (lo + hi), out);
        }
        a = b;
        value_a = value_b;
    }
}

/// \brief Appends the quartic `p`'s real roots in [0, 1] to `*out`.
/// \detail Its critical points, found the same way from the derivative's own, split [0, 1] into
///   monotone brackets. A critical point where `p` is 0 up to rounding is a double root, which no
///   sign change shows.
void addRoots(Coefficients<5> const& p, std::vector<double>* out) {
    Coefficients<4> const slope{p[1], 2.0 * p[2], 3.0 * p[3], 4.0 * p[4]};
    FewRoots bends;
    addRoots(Quadratic{slope[1], 2.0 * slope[2], 3.0 * slope[3]}, &bends);
    std::sort(bends.begin(), bends.end());
    FewRoots turns;
    addBracketedRoots(slope, bends, &turns);
    double size = 0.0;
    for (double const c : p) size += std::abs(c);
    for (double const t : turns) {
        if (std::abs(valueAt(p, t)) <= 1e-10 * size) out->push_back(t);
    }
    addBracketedRoots(p, turns, out);
}

/// \brief Appends every t in [0, 1] at which a point is `tube` away from a circle of radius `ring`
///   to `*out`; nothing when `tube` <= 0.
/// \detail `plan_sq` is the point's squared distance from the circle's axis, `height_sq` its
///   squared height over the circle's plane. A `ring` of about 0 is the centre point.
void addTorusRoots(Quadratic const& plan_sq, Quadratic const& height_sq, double ring, double tube,
                   std::vector<double>* out) {
    if (tube <= 0.0) return;
    Quadratic const q = plan_sq + height_sq + (ring * ring - tube * tube);
    if (ring < 1e-9) {
        addRoots(q, out);
        return;
    }
    double const k = 4.0 * ring * ring;
    addRoots(Coefficients<5>{q.c0 * q.c0 - k * plan_sq.c0, 2.0 * q.c0 * q.c1 - k * plan_sq.c1,
                             q.c1 * q.c1 + 2.0 * q.c0 * q.c2 - k * plan_sq.c2, 2.0 * q.c1 * q.c2,
                             q.c2 * q.c2},
             out);
}

/// \brief A point or disc of a pipe's cross-section a body can touch: a corner of a sweep end, or a
///   rounded lip.
struct Spot {
    double s = 0.0;
    double z = 0.0;
    double grow_mm = 0.0;  ///< The disc's radius; 0 for a corner.
};

/// \brief A straight cut's unit normal in the cross-section; the cut's line passes the pipe axis.
struct Cut {
    double s = 0.0;
    double z = 0.0;
};

/// \brief The features of a pipe's cross-section (s along its local x, z up, both from the pipe
///   axis): two shells and, unless the ring is closed, what finishes its two sweep ends.
struct PipeSection {
    double inner_mm = 0.0;
    double outer_mm = 0.0;
    std::vector<Spot> spots;
    std::vector<Cut> cuts;
};

/// \brief Replaces `*out` with the features of `pipe`'s cross-section.
/// \pre `pipe.kind` is k_arc or k_bend.
/// \detail Every sweep end has its two corners. A faced end (bendSweepEndFaced; both ends of an
///   arc) also has its rounded lip or its straight cut; a wall too thin for the overlap test to
///   round has the cut. The shell radii, the sweep at which the ring is closed and the half wall
///   from which a lip is round must equal those of collision.cpp's arcSectionOf and
///   arcSectionNearest.
void readSection(StructurePrimitive const& pipe, PipeSection* out) {
    double const thickness = std::max(0.0, pipe.thickness_mm);
    out->inner_mm = pipe.arc_concave ? pipe.radius_mm : std::max(0.0, pipe.radius_mm - thickness);
    out->outer_mm = pipe.arc_concave ? pipe.radius_mm + thickness : pipe.radius_mm;
    out->spots.clear();
    out->cuts.clear();
    if (pipe.sweep_rad >= 2.0 * std::numbers::pi - 1e-9) return;
    double const half_wall = 0.5 * (out->outer_mm - out->inner_mm);
    double const middle = 0.5 * (out->outer_mm + out->inner_mm);
    bool const rounded = pipe.arc_edge == ArcEdge::k_rounded && half_wall >= 1e-6;
    for (double const end : {pipe.sweep_start_rad, pipe.sweep_start_rad + pipe.sweep_rad}) {
        double const s = std::sin(end);
        double const z = -std::cos(end);
        out->spots.push_back({out->inner_mm * s, out->inner_mm * z, 0.0});
        out->spots.push_back({out->outer_mm * s, out->outer_mm * z, 0.0});
        if (pipe.kind == StructureKind::k_bend && !bendSweepEndFaced(pipe, end)) continue;
        if (rounded) {
            out->spots.push_back({middle * s, middle * z, half_wall});
        } else {
            out->cuts.push_back({-z, s});
        }
    }
}

/// \brief The body's axis over time in a cross-section's coordinates.
struct AxisPath {
    Linear s;
    std::array<Linear, 2> z;  ///< The heights of its bottom and top.
    std::size_t ends = 0;     ///< How many of `z` differ: 1 for a sphere.

    /// \brief The heights to solve for.
    [[nodiscard]] std::span<Linear const> heights() const { return {z.data(), ends}; }
};

/// \brief Appends every t at which a body in the cross-section's plane can begin to touch it: its
///   axis `reach` from a feature.
void addPlaneRoots(PipeSection const& section, AxisPath const& path, double reach,
                   std::vector<double>* out) {
    double const bore = section.inner_mm - reach;
    double const outside = section.outer_mm + reach;
    for (Linear const z : path.heights()) {
        Quadratic const radius_sq = square(path.s) + square(z);
        if (bore > 0.0) addRoots(radius_sq - bore * bore, out);
        addRoots(radius_sq - outside * outside, out);
        for (Cut const& cut : section.cuts) {
            Linear const off = combine(path.s, cut.s, z, cut.z);
            addRoots(off - reach, out);
            addRoots(off + reach, out);
        }
    }
    addRoots(path.s - outside, out);
    addRoots(path.s + outside, out);
    for (Spot const& spot : section.spots) {
        double const q = spot.grow_mm + reach;
        for (Linear const z : path.heights()) {
            addRoots(square(path.s - spot.s) + square(z - spot.z) - q * q, out);
        }
        addRoots(path.s - (spot.s + q), out);
        addRoots(path.s - (spot.s - q), out);
    }
}

/// \brief Appends every t at which a body beyond an end cross-section, `beyond` past its plane, can
///   begin to touch it: its axis `reach` from the face or from a feature of its outline.
void addEndRoots(PipeSection const& section, AxisPath const& path, Linear beyond, double reach,
                 std::vector<double>* out) {
    Quadratic const beyond_sq = square(beyond);
    double const reach_sq = reach * reach;
    addRoots(beyond - reach, out);
    addRoots(beyond + reach, out);
    for (Linear const z : path.heights()) {
        Quadratic const radius_sq = square(path.s) + square(z);
        addTorusRoots(radius_sq, beyond_sq, section.inner_mm, reach, out);
        addTorusRoots(radius_sq, beyond_sq, section.outer_mm, reach, out);
        for (Cut const& cut : section.cuts) {
            addRoots(square(combine(path.s, cut.s, z, cut.z)) + beyond_sq - reach_sq, out);
        }
    }
    addRoots(square(path.s - section.outer_mm) + beyond_sq - reach_sq, out);
    addRoots(square(path.s + section.outer_mm) + beyond_sq - reach_sq, out);
    for (Spot const& spot : section.spots) {
        for (Linear const z : path.heights()) {
            addTorusRoots(square(path.s - spot.s) + square(z - spot.z), beyond_sq, spot.grow_mm,
                          reach, out);
        }
        addRoots(square(path.s - (spot.s + spot.grow_mm)) + beyond_sq - reach_sq, out);
        addRoots(square(path.s - (spot.s - spot.grow_mm)) + beyond_sq - reach_sq, out);
    }
}

/// \brief Appends every t at which a body over a bend's revolution can begin to touch it: its axis
///   `reach` from a revolved feature.
/// \detail `plan_sq` is the axis's squared distance from the bend axis, `heights` those of its
///   ends, `ring` the bend radius.
void addRevolvedRoots(PipeSection const& section, double ring, Quadratic const& plan_sq,
                      std::span<Linear const> heights, double reach, std::vector<double>* out) {
    auto const add_cylinder = [&](double radius) { addRoots(plan_sq - radius * radius, out); };
    for (Linear const z : heights) {
        addTorusRoots(plan_sq, square(z), ring, section.inner_mm - reach, out);
        addTorusRoots(plan_sq, square(z), ring, section.outer_mm + reach, out);
        for (Cut const& cut : section.cuts) {
            for (double const side : {reach, -reach}) {
                Linear const rest{side + cut.s * ring - cut.z * z.c0, -cut.z * z.c1};
                if (std::abs(cut.s) < 1e-9) {
                    addRoots(rest, out);
                } else {
                    addRoots(plan_sq * (cut.s * cut.s) - square(rest), out);
                }
            }
        }
    }
    add_cylinder(ring + section.outer_mm + reach);
    add_cylinder(ring - section.outer_mm - reach);
    for (Spot const& spot : section.spots) {
        double const q = spot.grow_mm + reach;
        for (Linear const z : heights) {
            addTorusRoots(plan_sq, square(z - spot.z), std::abs(ring + spot.s), q, out);
        }
        add_cylinder(ring + spot.s + q);
        add_cylinder(ring + spot.s - q);
    }
}

/// \brief The body's axis bottom relative to a pipe's centre, over the searched path as [0, 1].
struct CentredPath {
    Linear x;
    Linear y;
    Linear z;
    double axis_mm = 0.0;

    /// \brief The axis over in-plane coordinate `s`, its heights lowered by `lift`.
    [[nodiscard]] AxisPath over(Linear s, Linear lift) const {
        Linear const bottom = combine(z, 1.0, lift, -1.0);
        return {s, {bottom, bottom + axis_mm}, axis_mm > 0.0 ? std::size_t{2} : std::size_t{1}};
    }
};

/// \brief Appends every t at which the body can begin to touch the arc: within its length the
///   cross-section's own plane, past an end that end's face, and the times it changes over.
void addArcTimes(StructurePrimitive const& arc, PipeSection const& section, CentredPath const& path,
                 double reach, std::vector<double>* out) {
    double const cos_yaw = std::cos(arc.yaw_rad);
    double const sin_yaw = std::sin(arc.yaw_rad);
    Linear const across = combine(path.x, cos_yaw, path.y, sin_yaw);
    Linear const along = combine(path.x, -sin_yaw, path.y, cos_yaw);
    double const half = 0.5 * arc.length_mm;
    std::array<double, 4> stops{0.0, 0.0, 0.0, 1.0};
    if (along.c1 != 0.0) {
        double const low = (-half - along.c0) / along.c1;
        double const high = (half - along.c0) / along.c1;
        stops[1] = std::clamp(std::min(low, high), 0.0, 1.0);
        stops[2] = std::clamp(std::max(low, high), 0.0, 1.0);
    }
    for (std::size_t i = 0; i + 1 < stops.size(); ++i) {
        double const from = stops[i];
        double const to = stops[i + 1];
        if (from > 0.0 && from < 1.0) {
            addInside(from, out);
            addInside(from + k_after_crossing, out);
        }
        if (to <= from) continue;
        double const middle = along.c0 + along.c1 * (0.5 * (from + to));
        std::size_t const first = out->size();
        if (std::abs(middle) <= half) {
            addPlaneRoots(section, path.over(across, along * arc.slope), reach, out);
        } else {
            double const end = std::copysign(half, middle);
            addEndRoots(section, path.over(across, {arc.slope * end, 0.0}), along - end, reach,
                        out);
        }
        out->erase(std::remove_if(out->begin() + static_cast<std::ptrdiff_t>(first), out->end(),
                                  [&](double t) { return t < from - 1e-12 || t > to + 1e-12; }),
                   out->end());
    }
}

/// \brief Appends every t at which the body can begin to touch the bend: its revolution, both end
///   faces of an open one, and the times it crosses their planes.
void addBendTimes(StructurePrimitive const& bend, PipeSection const& section,
                  CentredPath const& path, double reach, std::vector<double>* out) {
    AxisPath const upright = path.over({}, {});
    addRevolvedRoots(section, bend.bend_radius_mm, square(path.x) + square(path.y),
                     upright.heights(), reach, out);
    if (bend.bend_rad >= 2.0 * std::numbers::pi - 1e-9) return;
    for (double const phi : {0.0, bend.bend_rad}) {
        double const u_x = std::cos(bend.yaw_rad + phi);
        double const u_y = std::sin(bend.yaw_rad + phi);
        Linear const beyond = combine(path.x, -u_y, path.y, u_x);
        Linear const s = combine(path.x, u_x, path.y, u_y) - bend.bend_radius_mm;
        addEndRoots(section, path.over(s, {}), beyond, reach, out);
        if (beyond.c1 == 0.0) continue;
        double const crossing = -beyond.c0 / beyond.c1;
        addInside(crossing, out);
        addInside(crossing + k_after_crossing, out);
    }
}

/// \brief The first touch at a t in [t_from, min(t_to, t_max)] with an arc or a bend.
/// \pre 0 <= t_from <= min(t_to, t_max); `pipe.kind` is k_arc or k_bend.
/// \detail The body can begin to touch only where its axis is at the aimed distance from one of the
///   pipe's features, a root of a polynomial of degree at most 4, or where it enters another part
///   of the pipe. Those times are tried in order; the first at which it touches is the hit. Surplus
///   times cost one overlap test each. The roots are solved over [t_from, t_to], whatever `t_max`,
///   so a hit's t does not depend on `t_max`. The working lists are kept per thread, so a query
///   does not allocate once they have grown.
std::optional<FirstHit> pipeHit(StructurePrimitive const& pipe, MovingBody const& body,
                                double t_from, double t_to, double t_max) {
    if (std::optional<FirstHit> const hit = touchAt(pipe, body, t_from)) return hit;
    double const span = t_to - t_from;
    Vec3<double> const start = body.bottom_mm + body.motion_mm * t_from;
    Vec3<double> const motion = body.motion_mm * span;
    CentredPath const path{{start.x - pipe.center_x_mm, motion.x},
                           {start.y - pipe.center_y_mm, motion.y},
                           {start.z - pipe.center_z_mm, motion.z},
                           body.axis_mm};
    double const reach = body.radius_mm + k_aim_mm;
    thread_local PipeSection section;
    thread_local std::vector<double> times;
    readSection(pipe, &section);
    times.clear();
    if (pipe.kind == StructureKind::k_arc) {
        addArcTimes(pipe, section, path, reach, &times);
    } else {
        addBendTimes(pipe, section, path, reach, &times);
    }
    std::sort(times.begin(), times.end());
    double const t_end = std::min(t_to, t_max);
    for (double const time : times) {
        double const t = t_from + span * time;
        if (t >= t_end) break;
        if (std::optional<FirstHit> const hit = touchAt(pipe, body, t)) return hit;
    }
    return touchAt(pipe, body, t_end);
}

}  // namespace

std::optional<FirstHit> firstHit(StructurePrimitive const& solid, MovingBody const& body,
                                 double t_max) {
    BoundingSphere const bound = boundingSphere(solid);
    double const reach = bound.radius.numerical_value_in(mm) + body.radius_mm + 0.5 * body.axis_mm +
                         k_bound_margin_mm;
    Vec3<double> const offset{
        body.bottom_mm.x - bound.center.x.numerical_value_in(mm),
        body.bottom_mm.y - bound.center.y.numerical_value_in(mm),
        body.bottom_mm.z + 0.5 * body.axis_mm - bound.center.z.numerical_value_in(mm)};
    double const speed_sq = dot(body.motion_mm, body.motion_mm);
    double const outside = dot(offset, offset) - reach * reach;
    if (speed_sq <= 0.0) return outside > 0.0 ? std::nullopt : touchAt(solid, body, 0.0);

    double const along = dot(offset, body.motion_mm);
    double const discriminant = along * along - speed_sq * outside;
    if (discriminant < 0.0) return std::nullopt;
    double const root = std::sqrt(discriminant);
    double const t_from = std::max(0.0, (-along - root) / speed_sq);
    double const t_to = std::min(1.0, (-along + root) / speed_sq);
    if (t_from > std::min(t_to, t_max)) return std::nullopt;
    if (solid.kind == StructureKind::k_arc || solid.kind == StructureKind::k_bend) {
        return pipeHit(solid, body, t_from, t_to, t_max);
    }
    return convexHit(solid, body, t_from, std::min(t_to, t_max));
}

std::optional<SolidHit> firstSolidHit(SolidSet const& solids, MovingBody const& body,
                                      std::span<std::size_t const> skipped) {
    double const grow = body.radius_mm + k_solid_query_pad_mm;
    Vec3<double> const margin{grow, grow, grow};
    Vec3<double> const axis{0.0, 0.0, body.axis_mm};
    Vec3<double> const from = body.bottom_mm;
    Vec3<double> const to = from + body.motion_mm;
    StructureBox const path{
        Vec3<double>{std::min(from.x, to.x), std::min(from.y, to.y), std::min(from.z, to.z)} -
            margin,
        Vec3<double>{std::max(from.x, to.x), std::max(from.y, to.y), std::max(from.z, to.z)} +
            axis + margin};
    StructureGrid const* const grid = solids.grid();
    std::optional<SolidHit> best;
    double t_max = 1.0;
    forEachSolidCandidate(solids, path, [&](std::size_t i) {
        if (best && t_max <= 0.0) return;
        if (std::ranges::find(skipped, i) != skipped.end()) return;
        if (grid != nullptr && i < solids.staticCount()) {
            StructureBox const& box = grid->boxes[i];
            StructureBox const grown{box.min_mm - axis - margin, box.max_mm + margin};
            if (!segmentMeetsBox(grown, from, body.motion_mm, t_max)) return;
        }
        std::optional<FirstHit> const hit = firstHit(solids[i], body, t_max);
        if (!hit || (best && hit->t >= t_max)) return;
        best = SolidHit{i, *hit};
        t_max = hit->t;
    });
    return best;
}

}  // namespace unbound
