#include "src/unbound/animation/thruster_firing.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "unbound/modelling/suit/body_solid.hpp"

namespace unbound {

namespace {

/// \brief Cells on one face of the direction grid.
constexpr std::size_t k_cells_per_face =
    k_thruster_clearance_cells_per_edge * k_thruster_clearance_cells_per_edge;

/// \brief `v` in millimetres.
double mmOf(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }

/// \brief `o` as `(right, forward, up)` millimetres.
Vec3<double> pointOf(FrameOffsetMm const& o) {
    return {mmOf(o.right), mmOf(o.forward), mmOf(o.up)};
}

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

std::optional<std::size_t> flameObstaclePart(std::span<BodyPart const> parts,
                                             Vec3<double> const& center, MilliMeterI32 radius,
                                             Vec3<double> const& exhaust, MilliMeterF64 length) {
    double const reach = length.numerical_value_in(mm);
    double const step = detail::k_exhaust_sample_step_mm;
    double const start = k_pod_outlet_depth_share * mmOf(radius);
    double const margin = k_thruster_clearance_margin_mm;
    double const widest = thrusterFlameRadiusMm(radius, 0.0, reach);
    auto const last = static_cast<std::int64_t>(std::ceil(reach / step));
    Vec3<double> const outlet = center + (exhaust * start);
    for (std::size_t j = 0; j < parts.size(); ++j) {
        BodyPart const& part = parts[j];
        if (!isThrusterObstacle(part.kind)) continue;
        Bounds const bounds = solidBounds(part, widest + margin + 1.0);
        auto const [low, high] = rangeInside(bounds, outlet, exhaust, reach);
        if (low > high) continue;
        std::int64_t const first_sample =
            std::max<std::int64_t>(0, static_cast<std::int64_t>(std::floor(low / step)) - 1);
        std::int64_t const last_sample =
            std::min(last, static_cast<std::int64_t>(std::ceil(high / step)) + 1);
        for (std::int64_t k = first_sample; k <= last_sample; ++k) {
            double const along = std::min(step * static_cast<double>(k), reach);
            Vec3<double> const p = outlet + (exhaust * along);
            double const flame = thrusterFlameRadiusMm(radius, along, reach);
            if (bodyPartOutsideMm(part, p.x, p.y, p.z) < flame + margin) return j;
        }
    }
    return std::nullopt;
}

bool exhaustClearsBody(suit::SuitType suit, std::size_t index, Vec3<double> const& exhaust,
                       MilliMeterF64 length) {
    ThrusterGeometry const& pod = suitThrusters(suit)[index];
    return !flameObstaclePart(suitBody(suit), pointOf(pod.center), pod.radius, exhaust, length)
                .has_value();
}

ThrusterClearance buildThrusterClearance(suit::SuitType suit, MilliMeterF64 length) {
    ThrusterClearance table;
    for (auto& row : table.nearest) row.fill(k_thruster_no_clear_cell);
    std::array<Vec3<double>, k_thruster_clearance_cells> centers{};
    std::array<std::size_t, k_thruster_clearance_cells> mirror{};
    for (std::size_t c = 0; c < centers.size(); ++c) centers[c] = thrusterClearanceCellCenter(c);
    for (std::size_t c = 0; c < centers.size(); ++c) {
        mirror[c] = thrusterClearanceCell({-centers[c].x, centers[c].y, centers[c].z});
    }
    std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
    table.pods = pods.size();
    for (std::size_t i = 0; i < table.pods; ++i) {
        bool const left = pods[i].side == ThrusterSide::k_left;
        double const outboard = left ? -1.0 : 1.0;
        std::vector<std::size_t> clear_cells;
        for (std::size_t c = 0; c < centers.size(); ++c) {
            if (!exhaustClearsBody(suit, i, centers[c], length)) continue;
            table.clear[i].set(c);
            clear_cells.push_back(c);
        }
        if (clear_cells.empty()) continue;
        auto const tie_index = [&](std::size_t n) { return left ? mirror[n] : n; };
        for (std::size_t c = 0; c < centers.size(); ++c) {
            if (table.clear[i].test(c)) {
                table.nearest[i][c] = static_cast<std::uint16_t>(c);
                continue;
            }
            std::size_t best = clear_cells.front();
            for (std::size_t const n : clear_cells) {
                double const d = dot(centers[n], centers[c]);
                double const best_dot = dot(centers[best], centers[c]);
                if (d != best_dot) {
                    if (d > best_dot) best = n;
                    continue;
                }
                double const side = outboard * centers[n].x;
                double const best_side = outboard * centers[best].x;
                if (side > best_side || (side == best_side && tie_index(n) < tie_index(best))) {
                    best = n;
                }
            }
            table.nearest[i][c] = static_cast<std::uint16_t>(best);
        }
    }
    return table;
}

}  // namespace unbound
