/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/kinematics/rope.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>

#include "unbound/common/units.hpp"
#include "unbound/common/weapon/grapple.hpp"

namespace unbound {

namespace {

constexpr double k_two_pi = 2.0 * std::numbers::pi;

constexpr int k_max_arc_points = 64;

double length(Vec3<double> const& v) { return std::sqrt(dot(v, v)); }

Vec3<double> toMm(Vec3Point<ExactLength> const& p) {
    return {static_cast<double>(p.x.numerical_value_in(mm)),
            static_cast<double>(p.y.numerical_value_in(mm)),
            static_cast<double>(p.z.numerical_value_in(mm))};
}

Vec3<double> unit(Vec3<double> const& v) {
    double const l = length(v);
    return l > 0.0 ? v / l : Vec3<double>{};
}

// ISSUE 26-11-24-13 yaw-only: k_edge pivots on a pitched or rolled box or wedge sit on the untilted
// edges
Vec3<double> localToWorld(StructurePrimitive const& s, double x, double y, double z) {
    double const c = std::cos(s.yaw_rad);
    double const sn = std::sin(s.yaw_rad);
    return {s.center_x_mm + c * x - sn * y, s.center_y_mm + sn * x + c * y, s.center_z_mm + z};
}

RopeAxis edgeAxis(Vec3<double> const& start, Vec3<double> const& end, double rope_radius_mm) {
    Vec3<double> const span = end - start;
    return RopeAxis{start, unit(span), rope_radius_mm, 0.0, length(span)};
}

std::optional<RopeAxis> boxEdge(StructurePrimitive const& s, std::uint8_t feature,
                                double rope_radius_mm) {
    if (feature > 11) return std::nullopt;
    double const hx = s.half_x_mm;
    double const hy = s.half_y_mm;
    double const hz = s.half_z_mm;
    std::array<Vec3<double>, 4> const bottom{
        localToWorld(s, -hx, -hy, -hz), localToWorld(s, hx, -hy, -hz), localToWorld(s, hx, hy, -hz),
        localToWorld(s, -hx, hy, -hz)};
    double const top_min_x = -hx + s.top_inset_neg_x_mm;
    double const top_max_x = hx - s.top_inset_pos_x_mm;
    double const top_min_y = -hy + s.top_inset_neg_y_mm;
    double const top_max_y = hy - s.top_inset_pos_y_mm;
    std::array<Vec3<double>, 4> const top{
        localToWorld(s, top_min_x, top_min_y, hz), localToWorld(s, top_max_x, top_min_y, hz),
        localToWorld(s, top_max_x, top_max_y, hz), localToWorld(s, top_min_x, top_max_y, hz)};
    std::size_t const i = feature % 4;
    if (feature < 4) return edgeAxis(bottom[i], bottom[(i + 1) % 4], rope_radius_mm);
    if (feature < 8) return edgeAxis(top[i], top[(i + 1) % 4], rope_radius_mm);
    return edgeAxis(bottom[i], top[i], rope_radius_mm);
}

std::optional<RopeAxis> wedgeEdge(StructurePrimitive const& s, std::uint8_t feature,
                                  double rope_radius_mm) {
    if (feature > 8) return std::nullopt;
    double const hx = s.half_x_mm;
    double const hy = s.half_y_mm;
    double const hz = s.half_z_mm;
    std::array<Vec3<double>, 4> const bottom{
        localToWorld(s, -hx, -hy, -hz), localToWorld(s, hx, -hy, -hz), localToWorld(s, hx, hy, -hz),
        localToWorld(s, -hx, hy, -hz)};
    Vec3<double> const ridge1 = localToWorld(s, hx, -hy, hz);
    Vec3<double> const ridge2 = localToWorld(s, hx, hy, hz);
    switch (feature) {
        case 4:
            return edgeAxis(ridge1, ridge2, rope_radius_mm);
        case 5:
            return edgeAxis(bottom[1], ridge1, rope_radius_mm);
        case 6:
            return edgeAxis(bottom[2], ridge2, rope_radius_mm);
        case 7:
            return edgeAxis(bottom[0], ridge1, rope_radius_mm);
        case 8:
            return edgeAxis(bottom[3], ridge2, rope_radius_mm);
        default:
            return edgeAxis(bottom[feature], bottom[(feature + 1) % 4], rope_radius_mm);
    }
}

/// \brief The side axis of frustum `s`, with the one radius its surface has at the mean height of
///   the two rope neighbours.
/// \todo ISSUE 26-12-22-35 Ropes snap on tapered towers
RopeAxis frustumSide(StructurePrimitive const& s, Vec3<double> const& far_side_mm,
                     Vec3<double> const& owner_side_mm, double rope_radius_mm) {
    double const height = 2.0 * s.half_z_mm;
    Vec3<double> const origin{s.center_x_mm, s.center_y_mm, s.center_z_mm - s.half_z_mm};
    double const mean_z =
        std::clamp(0.5 * (far_side_mm.z + owner_side_mm.z) - origin.z, 0.0, std::max(height, 0.0));
    double const surface = height > 0.0
                               ? s.radius_mm + (s.top_radius_mm - s.radius_mm) * mean_z / height
                               : s.radius_mm;
    return RopeAxis{origin, {0.0, 0.0, 1.0}, surface + rope_radius_mm, 0.0, height};
}

RopeAxis sphereAxis(StructurePrimitive const& s, Vec3<double> const& far_side_mm,
                    Vec3<double> const& owner_side_mm, double rope_radius_mm) {
    constexpr double k_degenerate_mm2 = 1e-6;
    Vec3<double> const centre{s.center_x_mm, s.center_y_mm, s.center_z_mm};
    Vec3<double> const far_rel = far_side_mm - centre;
    Vec3<double> direction = cross(far_rel, owner_side_mm - centre);
    if (length(direction) < k_degenerate_mm2) direction = cross(far_rel, Vec3<double>{0, 0, 1});
    if (length(direction) < k_degenerate_mm2) direction = cross(far_rel, Vec3<double>{1, 0, 0});
    if (length(direction) < k_degenerate_mm2) direction = Vec3<double>{0, 0, 1};
    double const inf = std::numeric_limits<double>::infinity();
    return RopeAxis{centre, unit(direction), s.radius_mm + rope_radius_mm, -inf, inf};
}

/// \brief The side axis of capsule `s`: origin at its lower axis end, direction its axis.
RopeAxis capsuleSide(StructurePrimitive const& s, double rope_radius_mm) {
    Vec3<double> const direction{std::cos(s.yaw_rad) * std::sin(s.pitch_rad),
                                 std::sin(s.yaw_rad) * std::sin(s.pitch_rad),
                                 std::cos(s.pitch_rad)};
    Vec3<double> const origin =
        Vec3<double>{s.center_x_mm, s.center_y_mm, s.center_z_mm} - direction * s.half_z_mm;
    return RopeAxis{origin, direction, s.radius_mm + rope_radius_mm, 0.0, 2.0 * s.half_z_mm};
}

}  // namespace

std::optional<RopeAxis> ropePivotAxis(StructurePrimitive const& structure, RopePivotKind kind,
                                      std::uint8_t feature, Vec3<double> const& far_side_mm,
                                      Vec3<double> const& owner_side_mm, double rope_radius_mm) {
    if (kind == RopePivotKind::k_edge) {
        if (structure.kind == StructureKind::k_box) {
            return boxEdge(structure, feature, rope_radius_mm);
        }
        if (structure.kind == StructureKind::k_wedge) {
            return wedgeEdge(structure, feature, rope_radius_mm);
        }
        return std::nullopt;
    }
    if (kind != RopePivotKind::k_round || feature != 0) return std::nullopt;
    if (structure.kind == StructureKind::k_frustum) {
        return frustumSide(structure, far_side_mm, owner_side_mm, rope_radius_mm);
    }
    if (structure.kind == StructureKind::k_sphere) {
        return sphereAxis(structure, far_side_mm, owner_side_mm, rope_radius_mm);
    }
    if (structure.kind == StructureKind::k_capsule) return capsuleSide(structure, rope_radius_mm);
    return std::nullopt;
}

PivotSolution solvePivot(RopeAxis const& axis, int winding, double previous_wrapped_rad,
                         Vec3<double> const& far_side_mm, Vec3<double> const& owner_side_mm,
                         bool clamp_to_extent) {
    constexpr double k_degenerate_mm = 1e-9;
    Vec3<double> const& dir = axis.direction;
    double const r = axis.radius_mm;
    double const w = static_cast<double>(winding);

    Vec3<double> const rel_a = far_side_mm - axis.origin_mm;
    Vec3<double> const rel_p = owner_side_mm - axis.origin_mm;
    double const z_a = dot(rel_a, dir);
    double const z_p = dot(rel_p, dir);
    Vec3<double> const perp_a = rel_a - dir * z_a;
    Vec3<double> e1 = unit(perp_a);
    if (length(perp_a) < k_degenerate_mm) {
        e1 = cross(dir, Vec3<double>{1, 0, 0});
        if (length(e1) < k_degenerate_mm) e1 = cross(dir, Vec3<double>{0, 1, 0});
        e1 = unit(e1);
    }
    Vec3<double> const e2 = cross(dir, e1);

    struct Side {
        double phi = 0.0;
        double alpha = 0.0;
        double tangent = 0.0;
    };
    auto const side = [&](Vec3<double> const& rel) {
        double const q1 = dot(rel, e1);
        double const q2 = dot(rel, e2);
        double const d = std::max(std::hypot(q1, q2), r);
        double const alpha =
            r > 0.0 ? std::acos(std::clamp(r / d, -1.0, 1.0)) : std::numbers::pi / 2;
        return Side{std::atan2(q2, q1), alpha, std::sqrt(std::max(0.0, d * d - r * r))};
    };
    Side const a = side(rel_a);
    Side const p = side(rel_p);
    double const tau_a = a.phi + w * a.alpha;
    double const tau_p = p.phi - w * p.alpha;
    double theta_geo = std::fmod(w * (tau_p - tau_a), k_two_pi);
    if (theta_geo < 0.0) theta_geo += k_two_pi;
    if (theta_geo >= k_two_pi) theta_geo -= k_two_pi;

    double const k_low = std::floor((previous_wrapped_rad - theta_geo) / k_two_pi);
    double const low = theta_geo + k_two_pi * k_low;
    double const high = low + k_two_pi;
    double const wrapped =
        std::abs(high - previous_wrapped_rad) < std::abs(low - previous_wrapped_rad) ? high : low;

    double const planar = a.tangent + r * wrapped + p.tangent;
    double const dz = z_p - z_a;
    double z_ta = z_a;
    double z_tp = z_a;
    if (planar != 0.0) {
        z_ta = z_a + dz * a.tangent / planar;
        z_tp = z_a + dz * (a.tangent + r * wrapped) / planar;
    }
    bool const inside_extent = z_ta >= axis.extent_min_mm && z_ta <= axis.extent_max_mm &&
                               z_tp >= axis.extent_min_mm && z_tp <= axis.extent_max_mm;
    if (clamp_to_extent) {
        z_ta = std::clamp(z_ta, axis.extent_min_mm, axis.extent_max_mm);
        z_tp = std::clamp(z_tp, axis.extent_min_mm, axis.extent_max_mm);
    }
    auto const contact = [&](double z, double tau) {
        return axis.origin_mm + dir * z + (e1 * std::cos(tau) + e2 * std::sin(tau)) * r;
    };

    PivotSolution solution;
    solution.far_point_mm = contact(z_ta, tau_a);
    solution.owner_point_mm = contact(z_tp, tau_p);
    solution.wrapped_rad = wrapped;
    solution.arc_length_mm = std::hypot(r * wrapped, z_tp - z_ta);
    solution.path_length_mm = length(far_side_mm - solution.far_point_mm) + solution.arc_length_mm +
                              length(solution.owner_point_mm - owner_side_mm);
    solution.holds = wrapped > 0.0 && (clamp_to_extent || inside_extent);
    return solution;
}

RopePath ropePath(AgentGrapple const& grapple, Vec3<double> const& owner_end_mm,
                  Vec3<double> const& far_end_mm, std::span<StructurePrimitive const> structures) {
    double const rope_radius_mm = weapon::k_grapple_spec.rope_radius.numerical_value_in(mm);
    std::size_t const count = grapple.pivot_count;
    RopePath path;
    path.points_mm.push_back(owner_end_mm);
    Vec3<double> leg_start = owner_end_mm;
    for (std::size_t i = 0; i < count; ++i) {
        RopePivot const& pivot = grapple.pivots[i];
        Vec3<double> const owner_point = toMm(pivot.owner_point);
        Vec3<double> const far_point = toMm(pivot.far_point);
        path.length_mm += length(owner_point - leg_start);
        path.points_mm.push_back(owner_point);

        Vec3<double> const far_neighbour =
            i + 1 < count ? toMm(grapple.pivots[i + 1].owner_point) : far_end_mm;
        Vec3<double> const owner_neighbour =
            i > 0 ? toMm(grapple.pivots[i - 1].far_point) : owner_end_mm;
        std::optional<RopeAxis> axis;
        if (pivot.structure < structures.size()) {
            axis = ropePivotAxis(structures[pivot.structure], pivot.kind, pivot.feature,
                                 far_neighbour, owner_neighbour, rope_radius_mm);
        }
        bool const distinct = length(far_point - owner_point) > 0.0;
        if (!axis.has_value()) {
            path.length_mm += length(far_point - owner_point);
        } else {
            double const wrapped = static_cast<double>(pivot.wrapped_urad) * 1e-6;
            double const z_owner = dot(owner_point - axis->origin_mm, axis->direction);
            double const z_far = dot(far_point - axis->origin_mm, axis->direction);
            path.length_mm += std::hypot(axis->radius_mm * wrapped, z_far - z_owner);
            if (pivot.kind == RopePivotKind::k_round) {
                int const samples = std::clamp(
                    static_cast<int>(std::ceil(wrapped / k_two_pi * k_rope_arc_samples_per_turn)),
                    1, k_max_arc_points);
                Vec3<double> const far_perp = far_point - axis->origin_mm - axis->direction * z_far;
                Vec3<double> e1 = unit(far_perp);
                if (length(far_perp) <= 0.0)
                    e1 = unit(cross(axis->direction, Vec3<double>{1, 0, 0}));
                Vec3<double> const e2 = cross(axis->direction, e1);
                double const turn = static_cast<double>(pivot.winding) * wrapped;
                for (int k = 1; k < samples; ++k) {
                    double const s = static_cast<double>(k) / samples;
                    double const angle = turn * (1.0 - s);
                    double const z = z_owner + (z_far - z_owner) * s;
                    path.points_mm.push_back(axis->origin_mm + axis->direction * z +
                                             (e1 * std::cos(angle) + e2 * std::sin(angle)) *
                                                 axis->radius_mm);
                }
            }
        }
        if (distinct) path.points_mm.push_back(far_point);
        leg_start = far_point;
    }
    path.length_mm += length(far_end_mm - leg_start);
    path.points_mm.push_back(far_end_mm);
    return path;
}

}  // namespace unbound
