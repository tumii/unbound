/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/animation/thruster_exhaust.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <utility>

#include "unbound/common/fundamental_types.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body_solid.hpp"

namespace unbound {

namespace {

/// \brief `v` in millimetres.
double mmOf(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }

/// \brief `o` as `(right, forward, up)` millimetres.
Vec3<double> pointOf(FrameOffsetMm const& o) {
    return {mmOf(o.right), mmOf(o.forward), mmOf(o.up)};
}

/// \brief Cells on one face of the direction grid.
constexpr std::size_t k_cells_per_face =
    k_thruster_clearance_cells_per_edge * k_thruster_clearance_cells_per_edge;

/// \brief Component `axis` (0 x, 1 y, 2 z) of `v`.
double component(Vec3<double> const& v, std::size_t axis) {
    return axis == 0 ? v.x : (axis == 1 ? v.y : v.z);
}

/// \brief An axis-aligned box in the body frame.
struct Bounds {
    Vec3<double> low;
    Vec3<double> high;
};

/// \brief An axis-aligned box holding every point `p` with `bodyPartOutsideMm(part, p) < grow`:
///   the solid grown by `grow` for the shapes whose value is the exact distance; for the
///   ellipsoid, whose value is `(k - 1) min(h)`, the ellipsoid scaled by `1 + grow / min(h)`.
Bounds solidBounds(BodyPart const& part, double grow) {
    Vec3<double> const a = pointOf(part.a);
    switch (part.shape) {
        case BodyPartShape::k_sphere: {
            double const reach = mmOf(part.radius) + grow;
            return {a - Vec3<double>{reach, reach, reach}, a + Vec3<double>{reach, reach, reach}};
        }
        case BodyPartShape::k_capsule: {
            Vec3<double> const b = pointOf(part.b);
            double const reach = std::max(mmOf(part.radius), mmOf(part.end_radius)) + grow;
            Vec3<double> const r{reach, reach, reach};
            return {Vec3<double>{std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)} - r,
                    Vec3<double>{std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)} + r};
        }
        case BodyPartShape::k_ellipsoid: {
            Vec3<double> const h = pointOf(part.half_extents);
            double const scale = 1.0 + (grow / std::min({h.x, h.y, h.z}));
            return {a - (h * scale), a + (h * scale)};
        }
        case BodyPartShape::k_box: {
            Vec3<double> half = pointOf(part.half_extents) + Vec3<double>{grow, grow, grow};
            half.x = std::max(half.x, mmOf(part.taper_bottom_half_right) + grow);
            half.y = std::max(half.y, mmOf(part.taper_bottom_half_forward) + grow);
            return {a - half, a + half};
        }
    }
    return {a, a};
}

/// \brief The range `[low, high]` of `s` in `[0, reach]` for which `origin + direction * s` lies
///   in `bounds`; `low > high` when there is none.
std::pair<double, double> rangeInside(Bounds const& bounds, Vec3<double> const& origin,
                                      Vec3<double> const& direction, double reach) {
    double low = 0.0;
    double high = reach;
    for (std::size_t axis = 0; axis < 3; ++axis) {
        double const at = component(origin, axis);
        double const along = component(direction, axis);
        double const lo = component(bounds.low, axis);
        double const hi = component(bounds.high, axis);
        if (std::fabs(along) < 1e-12) {
            if (at < lo || at > hi) return {1.0, 0.0};
            continue;
        }
        double const first = (lo - at) / along;
        double const second = (hi - at) / along;
        low = std::max(low, std::min(first, second));
        high = std::min(high, std::max(first, second));
    }
    return {low, high};
}

/// \brief Whether the jet direction `g` lies in the closure of `cell`: `g`'s component on the
///   cell's major axis has the face's sign and the largest magnitude (ties included), and each
///   other component, divided by it, is in the cell's closed interval `[-1 + 2 i / N, -1 + 2 (i +
///   1) / N]`. Exact: every component of `g` is -1, 0 or 1.
bool jetInCellClosure(JetDirection const& g, std::size_t cell) {
    std::array<I64, 3> const c{g.out, g.forward, g.up};
    std::size_t const face = cell / k_cells_per_face;
    std::size_t const within = cell % k_cells_per_face;
    std::size_t const major = face / 2;
    I64 const sign = face % 2 == 0 ? 1 : -1;
    I64 const top = c[major] * sign;
    if (top <= 0) return false;
    auto const n = static_cast<I64>(k_thruster_clearance_cells_per_edge);
    auto const inside = [&](I64 value, std::size_t index) {
        auto const i = static_cast<I64>(index);
        return top * ((2 * i) - n) <= n * value && n * value <= top * ((2 * (i + 1)) - n);
    };
    return inside(c[major == 0 ? 1 : 0], within / k_thruster_clearance_cells_per_edge) &&
           inside(c[major == 2 ? 1 : 2], within % k_thruster_clearance_cells_per_edge);
}

/// \brief The samples `[first, last]` of an exhaust of `reach` (mm) from `outlet` along `exhaust`
///   that can lie in `bounds` (one step either side of the range inside it); `first > last` when
///   none does.
std::pair<std::int64_t, std::int64_t> samplesInside(Bounds const& bounds,
                                                    Vec3<double> const& outlet,
                                                    Vec3<double> const& exhaust, double reach) {
    double const step = unbound::detail::k_exhaust_sample_step_mm;
    auto const [low, high] = rangeInside(bounds, outlet, exhaust, reach);
    if (low > high) return {1, 0};
    auto const last = static_cast<std::int64_t>(std::ceil(reach / step));
    return {std::max<std::int64_t>(0, static_cast<std::int64_t>(std::floor(low / step)) - 1),
            std::min(last, static_cast<std::int64_t>(std::ceil(high / step)) + 1)};
}

}  // namespace

std::size_t thrusterClearanceCell(Vec3<double> const& d) {
    std::array<double, 3> const c{d.x, d.y, d.z};
    std::size_t major = 0;
    for (std::size_t axis = 1; axis < 3; ++axis) {
        if (std::fabs(c[axis]) > std::fabs(c[major])) major = axis;
    }
    double const scale = std::fabs(c[major]);
    std::size_t const face = (2 * major) + (c[major] < 0.0 ? 1 : 0);
    std::size_t const first = major == 0 ? 1 : 0;
    std::size_t const second = major == 2 ? 1 : 2;
    auto const index_of = [scale](double value) {
        double const share = ((value / scale) + 1.0) / 2.0;
        double const cell =
            std::floor(share * static_cast<double>(k_thruster_clearance_cells_per_edge));
        return std::min(k_thruster_clearance_cells_per_edge - 1,
                        static_cast<std::size_t>(std::max(0.0, cell)));
    };
    return (face * k_cells_per_face) + (index_of(c[first]) * k_thruster_clearance_cells_per_edge) +
           index_of(c[second]);
}

Vec3<double> thrusterClearanceCellCenter(std::size_t cell) {
    std::size_t const face = cell / k_cells_per_face;
    std::size_t const within = cell % k_cells_per_face;
    std::size_t const major = face / 2;
    auto const n = static_cast<double>(k_thruster_clearance_cells_per_edge);
    auto const share = [n](std::size_t index) {
        return ((2.0 * static_cast<double>(index)) + 1.0 - n) / n;
    };
    double const u = share(within / k_thruster_clearance_cells_per_edge);
    double const v = share(within % k_thruster_clearance_cells_per_edge);
    double const sign = face % 2 == 0 ? 1.0 : -1.0;
    std::array<double, 3> c{};
    c[major] = sign;
    c[major == 0 ? 1 : 0] = u;
    c[major == 2 ? 1 : 2] = v;
    return normalized(Vec3<double>{c[0], c[1], c[2]});
}

namespace {

/// \brief The lowest index in `parts` of a part with `obstacle(part.kind)` that the exhaust column
///   comes too close to, by `flameObstaclePart`'s sampling rule.
template <typename Obstacle>
std::optional<std::size_t> firstObstacle(std::span<BodyPart const> parts,
                                         Vec3<double> const& center, MilliMeterI32 radius,
                                         Vec3<double> const& exhaust, MilliMeterF64 length,
                                         Obstacle const& obstacle) {
    double const reach = length.numerical_value_in(mm);
    double const step = unbound::detail::k_exhaust_sample_step_mm;
    double const start = k_pod_outlet_depth_share * mmOf(radius);
    double const margin = k_thruster_clearance_margin_mm;
    double const flame = k_pod_outlet_radius_share * mmOf(radius);
    auto const last = static_cast<std::int64_t>(std::ceil(reach / step));
    Vec3<double> const outlet = center + (exhaust * start);
    for (std::size_t j = 0; j < parts.size(); ++j) {
        BodyPart const& part = parts[j];
        if (!obstacle(part.kind)) continue;
        Bounds const bounds = solidBounds(part, flame + margin + 1.0);
        auto const [low, high] = rangeInside(bounds, outlet, exhaust, reach);
        if (low > high) continue;
        std::int64_t const first_sample =
            std::max<std::int64_t>(0, static_cast<std::int64_t>(std::floor(low / step)) - 1);
        std::int64_t const last_sample =
            std::min(last, static_cast<std::int64_t>(std::ceil(high / step)) + 1);
        for (std::int64_t k = first_sample; k <= last_sample; ++k) {
            double const along = std::min(step * static_cast<double>(k), reach);
            Vec3<double> const p = outlet + (exhaust * along);
            if (bodyPartOutsideMm(part, p.x, p.y, p.z) < flame + margin) return j;
        }
    }
    return std::nullopt;
}

}  // namespace

std::optional<std::size_t> flameObstaclePart(std::span<BodyPart const> parts,
                                             Vec3<double> const& center, MilliMeterI32 radius,
                                             Vec3<double> const& exhaust, MilliMeterF64 length) {
    return firstObstacle(parts, center, radius, exhaust, length,
                         [](BodyPartKind kind) { return isThrusterObstacle(kind); });
}

std::optional<std::size_t> flameObstaclePart(std::span<BodyPart const> parts,
                                             Vec3<double> const& center, MilliMeterI32 radius,
                                             Vec3<double> const& exhaust, MilliMeterF64 length,
                                             ThrusterRole role) {
    return firstObstacle(
        parts, center, radius, exhaust, length,
        [role, &exhaust](BodyPartKind kind) { return isThrusterObstacle(kind, role, exhaust); });
}

Vec3<double> thrusterClearanceCellRepresentative(std::size_t cell) {
    for (JetDirection const& g : k_jet_directions) {
        if (!jetInCellClosure(g, cell)) continue;
        return normalized(Vec3<double>{static_cast<double>(g.out), static_cast<double>(g.forward),
                                       static_cast<double>(g.up)});
    }
    return thrusterClearanceCellCenter(cell);
}

Vec3<double> thrusterJetDirection(std::size_t k, ThrusterSide side) {
    JetDirection const& g = k_jet_directions[k];
    double const sigma = side == ThrusterSide::k_left ? -1.0 : 1.0;
    return normalized(Vec3<double>{sigma * static_cast<double>(g.out),
                                   static_cast<double>(g.forward), static_cast<double>(g.up)});
}

bool thrusterForbidden(suit::SuitType suit, ThrusterRole role, ThrusterSide side,
                       Vec3<double> const& d) {
    if (role == ThrusterRole::k_heel_outer || role == ThrusterRole::k_heel_inner) {
        double const sign = side == ThrusterSide::k_left ? -1.0 : 1.0;
        Vec3<double> const w{sign * d.x, d.y, d.z};
        double const fire_cone =
            std::cos(static_cast<double>(k_heel_fire_cone.numerical_value_in(deg)) *
                     std::numbers::pi / 180.0);
        return magnitude(heelHullNearest(role, w)) < magnitude(w) * fire_cone;
    }
    U32 const mask = thrusterForbiddenMask(suit, role);
    Vec3<double> const unit = normalized(d);
    double const cone =
        std::cos(static_cast<double>(k_thruster_forbidden_cone.numerical_value_in(deg)) *
                 std::numbers::pi / 180.0);
    for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
        if ((mask & (U32{1} << k)) == 0) continue;
        if (dot(unit, thrusterJetDirection(k, side)) > cone) return true;
    }
    return false;
}

bool thrusterCellOpen(suit::SuitType suit, ThrusterRole role, ThrusterSide side, std::size_t cell) {
    if (!thrusterForbidden(suit, role, side, thrusterClearanceCellRepresentative(cell))) {
        return true;
    }
    if (!thrusterForbidden(suit, role, side, thrusterClearanceCellCenter(cell))) return true;
    std::size_t const face = cell / k_cells_per_face;
    std::size_t const within = cell % k_cells_per_face;
    std::size_t const major = face / 2;
    auto const n = static_cast<double>(k_thruster_clearance_cells_per_edge);
    double const i = static_cast<double>(within / k_thruster_clearance_cells_per_edge);
    double const j = static_cast<double>(within % k_thruster_clearance_cells_per_edge);
    constexpr std::array<double, 5> k_quarters{0.0, 0.25, 0.5, 0.75, 1.0};
    for (double const a : k_quarters) {
        for (double const b : k_quarters) {
            bool const on_edge = a == 0.0 || a == 1.0 || b == 0.0 || b == 1.0;
            if (!on_edge) continue;
            std::array<double, 3> c{};
            c[major] = face % 2 == 0 ? 1.0 : -1.0;
            c[major == 0 ? 1 : 0] = -1.0 + (2.0 * (i + a) / n);
            c[major == 2 ? 1 : 2] = -1.0 + (2.0 * (j + b) / n);
            if (!thrusterForbidden(suit, role, side, Vec3<double>{c[0], c[1], c[2]})) return true;
        }
    }
    return false;
}

bool exhaustClearsSolid(Vec3<double> const& center, MilliMeterI32 radius,
                        Vec3<double> const& exhaust, MilliMeterF64 length,
                        std::array<double, 3> const& low, std::array<double, 3> const& high,
                        std::function<double(Vec3<double> const&)> const& outside) {
    double const reach = length.numerical_value_in(mm);
    double const step = unbound::detail::k_exhaust_sample_step_mm;
    double const need = (k_pod_outlet_radius_share * mmOf(radius)) + k_thruster_clearance_margin_mm;
    Vec3<double> const outlet = center + (exhaust * (k_pod_outlet_depth_share * mmOf(radius)));
    Bounds const bounds{.low = Vec3<double>{low[0] - need, low[1] - need, low[2] - need},
                        .high = Vec3<double>{high[0] + need, high[1] + need, high[2] + need}};
    auto const [first, last] = samplesInside(bounds, outlet, exhaust, reach);
    for (std::int64_t k = first; k <= last; ++k) {
        double const along = std::min(step * static_cast<double>(k), reach);
        if (outside(outlet + (exhaust * along)) < need) return false;
    }
    return true;
}

}  // namespace unbound
