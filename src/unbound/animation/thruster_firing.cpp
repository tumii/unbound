#include "src/unbound/animation/thruster_firing.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "src/unbound/animation/pack_shell.hpp"
#include "unbound/common/fundamental_types.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/thruster_field.hpp"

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
    double const step = unbound::detail::k_exhaust_sample_step_mm;
    double const start = k_pod_outlet_depth_share * mmOf(radius);
    double const margin = k_thruster_clearance_margin_mm;
    double const flame = k_pod_outlet_radius_share * mmOf(radius);
    auto const last = static_cast<std::int64_t>(std::ceil(reach / step));
    Vec3<double> const outlet = center + (exhaust * start);
    for (std::size_t j = 0; j < parts.size(); ++j) {
        BodyPart const& part = parts[j];
        if (!isThrusterObstacle(part.kind)) continue;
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

bool exhaustClearsBody(suit::SuitType suit, std::size_t index, Vec3<double> const& exhaust,
                       MilliMeterF64 length) {
    ThrusterGeometry const& pod = suitThrusters(suit)[index];
    return !flameObstaclePart(suitBody(suit), pointOf(pod.center), pod.radius, exhaust, length)
                .has_value();
}

bool exhaustClearsPack(suit::SuitType suit, std::size_t index, Vec3<double> const& exhaust,
                       MilliMeterF64 length) {
    ThrusterGeometry const& pod = suitThrusters(suit)[index];
    double const reach = length.numerical_value_in(mm);
    double const step = unbound::detail::k_exhaust_sample_step_mm;
    double const start = k_pod_outlet_depth_share * mmOf(pod.radius);
    double const need =
        (k_pod_outlet_radius_share * mmOf(pod.radius)) + k_thruster_clearance_margin_mm;
    auto const last = static_cast<std::int64_t>(std::ceil(reach / step));
    Vec3<double> const outlet = pointOf(pod.center) + (exhaust * start);
    PackBounds const shell = packShellBounds(suit);
    Bounds const bounds{.low = Vec3<double>{shell.low[0], shell.low[1], shell.low[2]} -
                               Vec3<double>{need, need, need},
                        .high = Vec3<double>{shell.high[0], shell.high[1], shell.high[2]} +
                                Vec3<double>{need, need, need}};
    auto const [low, high] = rangeInside(bounds, outlet, exhaust, reach);
    if (low > high) return true;
    std::int64_t const first_sample =
        std::max<std::int64_t>(0, static_cast<std::int64_t>(std::floor(low / step)) - 1);
    std::int64_t const last_sample =
        std::min(last, static_cast<std::int64_t>(std::ceil(high / step)) + 1);
    for (std::int64_t k = first_sample; k <= last_sample; ++k) {
        double const along = std::min(step * static_cast<double>(k), reach);
        Vec3<double> const p = outlet + (exhaust * along);
        if (packBodyOutsideMm(suit, p.x, p.y, p.z) < need) return false;
    }
    return true;
}

Vec3<double> thrusterClearanceCellRepresentative(std::size_t cell) {
    for (JetDirection const& g : k_jet_directions) {
        if (!jetInCellClosure(g, cell)) continue;
        return normalized(Vec3<double>{static_cast<double>(g.out), static_cast<double>(g.forward),
                                       static_cast<double>(g.up)});
    }
    return thrusterClearanceCellCenter(cell);
}

ThrusterClearance buildThrusterClearance(suit::SuitType suit, MilliMeterF64 length) {
    ThrusterClearance table = buildThrusterClearance(suitBody(suit), suitThrusters(suit), length);
    for (std::size_t c = 0; c < k_thruster_clearance_cells; ++c) {
        Vec3<double> const representative = thrusterClearanceCellRepresentative(c);
        for (std::size_t i = 0; i < table.pods; ++i) {
            if (table.clear[i].test(c) && !exhaustClearsPack(suit, i, representative, length)) {
                table.clear[i].reset(c);
            }
        }
    }
    return table;
}

ThrusterClearance buildThrusterClearance(std::span<BodyPart const> parts,
                                         std::span<ThrusterGeometry const> pods,
                                         MilliMeterF64 length) {
    ThrusterClearance table;
    std::array<Vec3<double>, k_thruster_clearance_cells> representatives{};
    for (std::size_t c = 0; c < representatives.size(); ++c) {
        representatives[c] = thrusterClearanceCellRepresentative(c);
    }
    table.pods = pods.size();
    for (std::size_t i = 0; i < table.pods; ++i) {
        Vec3<double> const center = pointOf(pods[i].center);
        for (std::size_t c = 0; c < representatives.size(); ++c) {
            if (!flameObstaclePart(parts, center, pods[i].radius, representatives[c], length)
                     .has_value()) {
                table.clear[i].set(c);
            }
        }
    }
    return table;
}

Vec3<double> thrusterJetDirection(std::size_t k, ThrusterSide side) {
    JetDirection const& g = k_jet_directions[k];
    double const sigma = side == ThrusterSide::k_left ? -1.0 : 1.0;
    return normalized(Vec3<double>{sigma * static_cast<double>(g.out),
                                   static_cast<double>(g.forward), static_cast<double>(g.up)});
}

bool thrusterForbidden(suit::SuitType suit, ThrusterRole role, ThrusterSide side,
                       Vec3<double> const& d) {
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

bool flameClearsOrb(Vec3<double> const& center, MilliMeterI32 radius, Vec3<double> const& axis,
                    MilliMeterF64 length, Vec3<double> const& orb_center,
                    MilliMeterI32 orb_radius) {
    double const r = mmOf(radius);
    double const start = k_pod_outlet_depth_share * r;
    double const reach = length.numerical_value_in(mm);
    Vec3<double> const from = center + (axis * start);
    double const along = std::clamp(dot(orb_center - from, axis), 0.0, reach);
    double const distance = magnitude(orb_center - (from + (axis * along)));
    return distance >=
           mmOf(orb_radius) + (k_pod_outlet_radius_share * r) + k_thruster_clearance_margin_mm;
}

bool thrusterPodAllows(suit::SuitType suit, ThrusterClearance const& clearance,
                       std::span<ThrusterPodInput const> pods, std::size_t index,
                       Vec3<double> const& v, MilliMeterF64 length) {
    std::span<ThrusterGeometry const> const specs = suitThrusters(suit);
    ThrusterPodInput const& pod = pods[index];
    Vec3<double> const b{dot(pod.right, v), dot(pod.forward, v), dot(pod.up, v)};
    if (thrusterForbidden(suit, specs[index].role, specs[index].side, b)) return false;
    if (!clearance.clear[index].test(thrusterClearanceCell(b))) return false;
    for (std::size_t j = 0; j < pods.size(); ++j) {
        if (j == index) continue;
        if (!flameClearsOrb(pod.center_mm, specs[index].radius, v, length, pods[j].center_mm,
                            specs[j].radius)) {
            return false;
        }
    }
    return true;
}

std::array<ThrusterFire, k_max_thrusters> thrusterFiring(suit::SuitType suit,
                                                         ThrusterClearance const& clearance,
                                                         std::span<ThrusterPodInput const> pods,
                                                         Vec3<double> const& heading_forward,
                                                         Vec3<double> const& exhaust, bool lit,
                                                         MilliMeterF64 length) {
    std::array<ThrusterFire, k_max_thrusters> fires{};
    if (!lit) {
        for (std::size_t i = 0; i < pods.size(); ++i) {
            Vec3<double> const& a = k_thruster_idle_axis;
            fires[i] = {
                .axis = (pods[i].right * a.x) + (pods[i].forward * a.y) + (pods[i].up * a.z),
                .firing = false};
        }
        return fires;
    }
    auto const ok = [&](std::size_t i, Vec3<double> const& v) {
        return thrusterPodAllows(suit, clearance, pods, i, v, length);
    };
    std::array<bool, k_max_thrusters> exact{};
    std::size_t exact_count = 0;
    for (std::size_t i = 0; i < pods.size(); ++i) {
        exact[i] = ok(i, exhaust);
        if (exact[i]) ++exact_count;
        fires[i] = {.axis = exhaust, .firing = exact[i]};
    }
    if (exact_count >= k_thruster_min_firing) return fires;
    struct Member {
        Vec3<double> direction;
        double share;
        std::size_t coverage;
    };
    std::array<Vec3<double>, 3> const axes{Vec3<double>{heading_forward.y, -heading_forward.x, 0.0},
                                           heading_forward, Vec3<double>{0.0, 0.0, 1.0}};
    std::vector<Member> members;
    for (Vec3<double> const& h : axes) {
        double const c = dot(exhaust, h);
        if (std::fabs(c) < k_thruster_split_min_share) continue;
        Member member{
            .direction = h * (c < 0.0 ? -1.0 : 1.0), .share = std::fabs(c), .coverage = 0};
        for (std::size_t j = 0; j < pods.size(); ++j) {
            if (ok(j, member.direction)) ++member.coverage;
        }
        members.push_back(member);
    }
    for (std::size_t i = 0; i < pods.size(); ++i) {
        if (exact[i]) continue;
        std::optional<std::size_t> best;
        for (std::size_t m = 0; m < members.size(); ++m) {
            if (!ok(i, members[m].direction)) continue;
            if (!best.has_value() || members[m].coverage < members[*best].coverage ||
                (members[m].coverage == members[*best].coverage &&
                 members[m].share > members[*best].share)) {
                best = m;
            }
        }
        if (best.has_value()) fires[i] = {.axis = members[*best].direction, .firing = true};
    }
    return fires;
}

std::vector<FieldViolation> thrusterFieldViolations(suit::SuitType suit,
                                                    std::span<BodyPart const> parts,
                                                    std::span<ThrusterGeometry const> pods,
                                                    MilliMeterF64 length) {
    std::vector<FieldViolation> violations;
    for (std::size_t i = 0; i < pods.size(); ++i) {
        U32 const forbidden = thrusterForbiddenMask(suit, pods[i].role);
        Vec3<double> const center = pointOf(pods[i].center);
        for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
            if ((forbidden & (U32{1} << k)) != 0) continue;
            Vec3<double> const d = thrusterJetDirection(k, pods[i].side);
            std::optional<std::size_t> const part =
                flameObstaclePart(parts, center, pods[i].radius, d, length);
            if (part.has_value()) {
                violations.push_back({.pod = i,
                                      .direction = k,
                                      .kind = FieldObstacleKind::k_body_part,
                                      .obstacle = *part});
            }
            for (std::size_t j = 0; j < pods.size(); ++j) {
                if (j == i) continue;
                if (!flameClearsOrb(center, pods[i].radius, d, length, pointOf(pods[j].center),
                                    pods[j].radius)) {
                    violations.push_back({.pod = i,
                                          .direction = k,
                                          .kind = FieldObstacleKind::k_orb,
                                          .obstacle = j});
                }
            }
        }
    }
    return violations;
}

std::vector<FieldViolation> suitThrusterFieldViolations(suit::SuitType suit, MilliMeterF64 length) {
    return thrusterFieldViolations(suit, suitBody(suit), suitThrusters(suit), length);
}

}  // namespace unbound
