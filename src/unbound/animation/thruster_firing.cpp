#include "src/unbound/animation/thruster_firing.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/animation/thruster_housing.hpp"
#include "unbound/modelling/suit/armor.hpp"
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

/// \brief The parts the exhaust test clears (`exhaustClearsBody`): every part of
///   `suitCoreBody(suit)` grown by the full `inflation` of the suit's proportions, the backpack
///   unchanged.
std::array<BodyPart, k_body_part_max> clearanceEnvelope(suit::SuitType suit) {
    MilliMeterI32 const inflation = suitGeometry(suit).body_proportions.inflation;
    std::span<BodyPart const> const core = suitCoreBody(suit);
    std::array<BodyPart, k_body_part_max> envelope{};
    for (std::size_t i = 0; i < envelope.size(); ++i) {
        envelope[i] =
            core[i].kind == BodyPartKind::k_backpack ? core[i] : inflatedPart(core[i], inflation);
    }
    return envelope;
}

/// \brief How far a flame keeps from a non-mount part of `kind` beyond the flame's own radius and
///   the margin: the armour that part may carry toward the pods (`exhaustClearsBody`'s `g`).
double partGrowth(ArmorLayout const& layout, BodyPartKind kind) {
    switch (kind) {
        case BodyPartKind::k_neck:
        case BodyPartKind::k_upper_arm:
        case BodyPartKind::k_forearm:
        case BodyPartKind::k_thigh:
        case BodyPartKind::k_shin:
        case BodyPartKind::k_shoulder_joint:
            return mmOf(armorReach(layout, kind));
        case BodyPartKind::k_chest:
        case BodyPartKind::k_abdomen:
            return layout.scale_mail ? 4.0 * mmOf(layout.scale_thickness) : 0.0;
        case BodyPartKind::k_head:
        case BodyPartKind::k_jaw:
        case BodyPartKind::k_yoke:
        case BodyPartKind::k_pelvis:
        case BodyPartKind::k_backpack:
        case BodyPartKind::k_elbow_joint:
        case BodyPartKind::k_hand:
        case BodyPartKind::k_hip_joint:
        case BodyPartKind::k_knee_joint:
        case BodyPartKind::k_ankle_joint:
        case BodyPartKind::k_foot:
            return 0.0;
    }
    return 0.0;
}

/// \brief An axis-aligned box in the body frame.
struct Bounds {
    Vec3<double> low;
    Vec3<double> high;
};

/// \brief The axis-aligned bounds of `part`'s solid grown by `grow` on every side.
Bounds partBounds(BodyPart const& part, double grow) {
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
        case BodyPartShape::k_ellipsoid:
        case BodyPartShape::k_box: {
            Vec3<double> half = pointOf(part.half_extents) + Vec3<double>{grow, grow, grow};
            half.x = std::max(half.x, mmOf(part.taper_bottom_half_right) + grow);
            return {a - half, a + half};
        }
    }
    return {a, a};
}

/// \brief `into` grown to cover `more`.
void cover(Bounds& into, Bounds const& more) {
    into.low = {std::min(into.low.x, more.low.x), std::min(into.low.y, more.low.y),
                std::min(into.low.z, more.low.z)};
    into.high = {std::max(into.high.x, more.high.x), std::max(into.high.y, more.high.y),
                 std::max(into.high.z, more.high.z)};
}

/// \brief Whether every point `p + exhaust * s`, `s >= 0`, lies outside `bounds`: `p` is outside
///   on some axis and `exhaust` does not turn back toward the box on that axis.
bool leavesForGood(Bounds const& bounds, Vec3<double> const& p, Vec3<double> const& exhaust) {
    for (std::size_t axis = 0; axis < 3; ++axis) {
        double const at = component(p, axis);
        double const along = component(exhaust, axis);
        if (at > component(bounds.high, axis) && along >= 0.0) return true;
        if (at < component(bounds.low, axis) && along <= 0.0) return true;
    }
    return false;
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

bool exhaustClearsBody(suit::SuitType suit, std::size_t index, Vec3<double> const& exhaust,
                       MilliMeterF64 length) {
    std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
    std::array<BodyPart, k_body_part_max> const body = clearanceEnvelope(suit);
    ArmorLayout const layout = armorLayout(suit);
    ThrusterGeometry const& pod = pods[index];
    Vec3<double> const center = pointOf(pod.center);
    double const radius = mmOf(pod.radius);
    Vec3<double> const idle = thrusterIdleAxis(pod.role, pod.side);
    if (thrusterHousingKind(pod.role) == ThrusterHousingKind::k_embedded) {
        double const tilt_limit = std::atan(k_pod_outlet_depth_share / k_pod_outlet_radius_share);
        if (dot(exhaust, idle) < std::cos(tilt_limit)) return false;
    } else {
        Vec3<double> const pivot{0.0, 1.0, 0.0};
        double const boss_block = std::atan(k_pod_outlet_radius_share / k_pod_outlet_depth_share) +
                                  std::asin(k_yoke_boss_share / k_yoke_reach_share);
        double const base_block = detail::thrusterAngleRad(k_yoke_base_half_angle) +
                                  std::asin(k_pod_outlet_radius_share / k_housing_recess_share);
        if (std::fabs(dot(exhaust, pivot)) > std::cos(boss_block)) return false;
        if (dot(exhaust, idle * -1.0) > std::cos(base_block)) return false;
    }

    double const reach = length.numerical_value_in(mm);
    double const widest_flame = thrusterFlameRadiusMm(pod.radius, 0.0, reach);
    double const margin = k_thruster_clearance_margin_mm;
    struct Obstacle {
        BodyPart const* part;
        double grow;
        bool mount;
    };
    std::vector<Obstacle> obstacles;
    obstacles.reserve(body.size());
    Bounds bounds{center, center};
    for (BodyPart const& part : body) {
        bool const mount = bodyPartOutsideMm(part, center.x, center.y, center.z) < radius;
        double const grow = mount ? 0.0 : partGrowth(layout, part.kind);
        obstacles.push_back({&part, grow, mount});
        cover(bounds, partBounds(part, grow + (mount ? 0.0 : widest_flame) + margin));
    }
    for (std::size_t other = 0; other < pods.size(); ++other) {
        if (other == index) continue;
        double const grow = mmOf(pods[other].radius) + widest_flame + margin;
        Vec3<double> const c = pointOf(pods[other].center);
        cover(bounds, {c - Vec3<double>{grow, grow, grow}, c + Vec3<double>{grow, grow, grow}});
    }
    ThrusterHousingSolid const housing = thrusterHousingSolid(suit, std::nullopt);
    cover(bounds, {housing.low - Vec3<double>{margin, margin, margin},
                   housing.high + Vec3<double>{margin, margin, margin}});

    double const start = k_pod_outlet_depth_share * radius;
    for (int k = 0;; ++k) {
        double const along = std::min(detail::k_exhaust_sample_step_mm * k, reach);
        Vec3<double> const p = center + exhaust * (start + along);
        if (leavesForGood(bounds, p, exhaust)) return true;
        double const flame = thrusterFlameRadiusMm(pod.radius, along, reach);
        for (Obstacle const& obstacle : obstacles) {
            double const outside = bodyPartOutsideMm(*obstacle.part, p.x, p.y, p.z);
            double const keep = obstacle.mount ? margin : obstacle.grow + flame + margin;
            if (outside < keep) return false;
        }
        for (std::size_t other = 0; other < pods.size(); ++other) {
            if (other == index) continue;
            double const keep = mmOf(pods[other].radius) + flame + margin;
            if (magnitude(p - pointOf(pods[other].center)) < keep) return false;
        }
        if (thrusterHousingDistance(housing, p) < margin) return false;
        if (along >= reach) return true;
    }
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

ThrusterAim thrusterAim(ThrusterClearance const& clearance, suit::SuitType suit, std::size_t index,
                        Vec3<double> const& wanted) {
    std::size_t const cell = thrusterClearanceCell(wanted);
    if (clearance.clear[index].test(cell)) return {.exhaust = wanted, .fires = true};
    ThrusterGeometry const& pod = suitThrusters(suit)[index];
    std::uint16_t const nearest = clearance.nearest[index][cell];
    if (nearest != k_thruster_no_clear_cell) {
        Vec3<double> const center = thrusterClearanceCellCenter(nearest);
        if (dot(center, normalized(wanted)) >=
            std::cos(detail::thrusterAngleRad(k_thruster_fire_cone))) {
            return {.exhaust = center, .fires = true};
        }
    }
    return {.exhaust = thrusterIdleAxis(pod.role, pod.side), .fires = false};
}

}  // namespace unbound
