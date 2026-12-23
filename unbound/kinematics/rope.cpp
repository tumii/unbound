/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/kinematics/rope.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>

#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/grapple.hpp"

namespace unbound {

namespace {

constexpr double k_two_pi = 2.0 * std::numbers::pi;

constexpr int k_max_arc_points = 64;

// A pipe's sweep or a bend of at least this angle closes on itself.
constexpr double k_closed_ring_rad = k_two_pi - 1e-9;

// A smaller taper counts as a cylinder.
constexpr double k_least_taper = 1e-6;

// An edge of a radius above this many rope radii is a rounded lip, drawn as an arc.
constexpr double k_lip_rope_radii = 1.5;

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

/// \brief The point (`x`, `y`, `z`) of the box or wedge `s`'s local frame in world: turned by
///   Rz(yaw_rad) Ry(pitch_rad) Rx(roll_rad), offset by the centre.
Vec3<double> localToWorld(StructurePrimitive const& s, double x, double y, double z) {
    double const cr = std::cos(s.roll_rad);
    double const sr = std::sin(s.roll_rad);
    double const cp = std::cos(s.pitch_rad);
    double const sp = std::sin(s.pitch_rad);
    double const cy = std::cos(s.yaw_rad);
    double const sy = std::sin(s.yaw_rad);
    double const rolled_y = cr * y - sr * z;
    double const rolled_z = sr * y + cr * z;
    double const pitched_x = cp * x + sp * rolled_z;
    double const pitched_z = cp * rolled_z - sp * x;
    return {s.center_x_mm + cy * pitched_x - sy * rolled_y,
            s.center_y_mm + sy * pitched_x + cy * rolled_y, s.center_z_mm + pitched_z};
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

/// \brief The side axis of frustum `s`: the cone a rope radius off its surface.
RopeAxis frustumSide(StructurePrimitive const& s, double rope_radius_mm) {
    double const height = 2.0 * s.half_z_mm;
    double const taper = height > 0.0 ? (s.top_radius_mm - s.radius_mm) / height : 0.0;
    Vec3<double> const origin{s.center_x_mm, s.center_y_mm, s.center_z_mm - s.half_z_mm};
    double const radius = s.radius_mm + rope_radius_mm * std::sqrt(1.0 + taper * taper);
    return RopeAxis{origin, {0.0, 0.0, 1.0}, radius, 0.0, height, taper};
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

/// \brief The two shell radii of a pipe's wall (arc or bend), in mm.
struct PipeWall {
    double inner_mm = 0.0;
    double outer_mm = 0.0;
};

PipeWall pipeWall(StructurePrimitive const& s) {
    double const thickness = std::max(0.0, s.thickness_mm);
    if (s.arc_concave) return {s.radius_mm, s.radius_mm + thickness};
    return {std::max(0.0, s.radius_mm - thickness), s.radius_mm};
}

/// \brief The horizontal frame of a pipe's cross-section turned by `yaw_rad`.
struct SectionFrame {
    Vec3<double> across;  ///< The section's local +x.
    Vec3<double> along;   ///< Out of the section's plane: an arc's local +y, a bend's way round.
};

SectionFrame sectionFrame(double yaw_rad) {
    Vec3<double> const across{std::cos(yaw_rad), std::sin(yaw_rad), 0.0};
    return {across, {-across.y, across.x, 0.0}};
}

/// \brief The straight axis along the arc `s`, sheared by its slope, through `middle_mm` at its
///   mid-length.
RopeAxis arcLine(StructurePrimitive const& s, Vec3<double> const& middle_mm, double radius_mm) {
    Vec3<double> along = sectionFrame(s.yaw_rad).along;
    along.z = s.slope;
    Vec3<double> const half = along * (0.5 * s.length_mm);
    return edgeAxis(middle_mm - half, middle_mm + half, radius_mm);
}

/// \brief The points `centre_mm` + `radius_mm` * (`u` cos a + `v` sin a), a in [`from_rad`,
///   `to_rad`]; `u` and `v` are orthogonal unit vectors.
struct CircleArc {
    Vec3<double> centre_mm;
    Vec3<double> u;
    Vec3<double> v;
    double radius_mm = 0.0;
    double from_rad = 0.0;
    double to_rad = 0.0;
};

Vec3<double> circlePoint(CircleArc const& circle, double angle_rad) {
    return circle.centre_mm +
           (circle.u * std::cos(angle_rad) + circle.v * std::sin(angle_rad)) * circle.radius_mm;
}

/// \brief The angle in [`low_rad`, `high_rad`] at which a rope from `far_mm` over `circle` to
///   `owner_mm` is shortest, by golden section.
double shortestAngle(CircleArc const& circle, double low_rad, double high_rad,
                     Vec3<double> const& far_mm, Vec3<double> const& owner_mm) {
    constexpr int k_search_steps = 40;
    constexpr double k_golden = std::numbers::phi - 1.0;
    auto const detour = [&](double angle_rad) {
        Vec3<double> const point = circlePoint(circle, angle_rad);
        return length(point - far_mm) + length(point - owner_mm);
    };
    double left = high_rad - (high_rad - low_rad) * k_golden;
    double right = low_rad + (high_rad - low_rad) * k_golden;
    double left_detour = detour(left);
    double right_detour = detour(right);
    for (int step = 0; step < k_search_steps; ++step) {
        if (left_detour <= right_detour) {
            high_rad = right;
            right = left;
            right_detour = left_detour;
            left = high_rad - (high_rad - low_rad) * k_golden;
            left_detour = detour(left);
        } else {
            low_rad = left;
            left = right;
            left_detour = right_detour;
            right = low_rad + (high_rad - low_rad) * k_golden;
            right_detour = detour(right);
        }
    }
    return 0.5 * (low_rad + high_rad);
}

/// \brief The tangent of `circle` where a rope from `far_mm` to `owner_mm` is shortest near
///   `near_mm`, wrapped at `radius_mm`; nullopt for a circle shrunk to a point.
/// \detail Searched within k_search_reach_rad of `near_mm`'s angle, inside the circle's range. The
///   tangent runs toward increasing angle and is unlimited, except that it ends at the contact
///   (t = 0) where the range ends, to within k_range_end_mm.
std::optional<RopeAxis> circleTangent(CircleArc circle, Vec3<double> const& far_mm,
                                      Vec3<double> const& owner_mm, Vec3<double> const& near_mm,
                                      double radius_mm) {
    constexpr double k_least_radius_mm = 1e-6;
    constexpr double k_search_reach_rad = 0.3;
    constexpr double k_range_end_mm = 0.5;
    constexpr double k_unlimited_mm = std::numeric_limits<double>::infinity();
    if (std::abs(circle.radius_mm) < k_least_radius_mm) return std::nullopt;
    if (circle.radius_mm < 0.0) {
        circle.radius_mm = -circle.radius_mm;
        circle.u = circle.u * -1.0;
        circle.v = circle.v * -1.0;
    }
    bool const closed = circle.to_rad - circle.from_rad >= k_closed_ring_rad;
    Vec3<double> const rel = near_mm - circle.centre_mm;
    double const middle = 0.5 * (circle.from_rad + circle.to_rad);
    double const near_rad =
        middle +
        std::remainder(std::atan2(dot(rel, circle.v), dot(rel, circle.u)) - middle, k_two_pi);
    double low = near_rad - k_search_reach_rad;
    double high = near_rad + k_search_reach_rad;
    if (!closed) {
        low = std::clamp(low, circle.from_rad, circle.to_rad);
        high = std::clamp(high, circle.from_rad, circle.to_rad);
    }
    double const best = shortestAngle(circle, low, high, far_mm, owner_mm);
    double const end_rad = k_range_end_mm / circle.radius_mm;
    bool const at_start = !closed && best - circle.from_rad < end_rad;
    bool const at_end = !closed && circle.to_rad - best < end_rad;
    return RopeAxis{circlePoint(circle, best),
                    circle.v * std::cos(best) - circle.u * std::sin(best), radius_mm,
                    at_start ? 0.0 : -k_unlimited_mm, at_end ? 0.0 : k_unlimited_mm};
}

/// \brief The horizontal circle a point of the bend `s`'s cross-section, `across_mm` from the
///   centreline and `up_mm` above it, runs on.
CircleArc bendCircle(StructurePrimitive const& s, double across_mm, double up_mm) {
    SectionFrame const frame = sectionFrame(s.yaw_rad);
    return {{s.center_x_mm, s.center_y_mm, s.center_z_mm + up_mm},
            frame.across,
            frame.along,
            s.bend_radius_mm + across_mm,
            0.0,
            std::min(s.bend_rad, k_two_pi)};
}

/// \brief The axis of the outer shell of the arc or bend `s`: its own axis, or the tangent of its
///   centreline where the rope crosses it.
std::optional<RopeAxis> pipeShell(StructurePrimitive const& s, Vec3<double> const& far_mm,
                                  Vec3<double> const& owner_mm, Vec3<double> const& near_mm,
                                  double rope_radius_mm) {
    double const radius = pipeWall(s).outer_mm + rope_radius_mm;
    if (s.kind == StructureKind::k_arc) {
        return arcLine(s, {s.center_x_mm, s.center_y_mm, s.center_z_mm}, radius);
    }
    return circleTangent(bendCircle(s, 0.0, 0.0), far_mm, owner_mm, near_mm, radius);
}

/// \brief The rim at one sweep end of the arc or bend `s`: `last` its end, else its start; `outer`
///   the edge on its outer shell, else on its inner one. A rounded lip has the inner one only,
///   which stands for the whole lip.
std::optional<RopeAxis> sweepEndRim(StructurePrimitive const& s, bool last, bool outer,
                                    Vec3<double> const& far_mm, Vec3<double> const& owner_mm,
                                    Vec3<double> const& near_mm, double rope_radius_mm) {
    if (s.sweep_rad >= k_closed_ring_rad) return std::nullopt;
    PipeWall const wall = pipeWall(s);
    bool const rounded = s.arc_edge == ArcEdge::k_rounded;
    if (rounded && outer) return std::nullopt;
    double const middle = 0.5 * (wall.inner_mm + wall.outer_mm);
    double const flat = outer ? wall.outer_mm : wall.inner_mm;
    double const from_axis = rounded ? middle : flat;
    double const lip = rounded ? 0.5 * (wall.outer_mm - wall.inner_mm) : 0.0;
    double const angle = s.sweep_start_rad + (last ? s.sweep_rad : 0.0);
    double const across = from_axis * std::sin(angle);
    double const up = -from_axis * std::cos(angle);
    double const radius = lip + rope_radius_mm;
    if (s.kind == StructureKind::k_bend) {
        return circleTangent(bendCircle(s, across, up), far_mm, owner_mm, near_mm, radius);
    }
    Vec3<double> const middle_mm = Vec3<double>{s.center_x_mm, s.center_y_mm, s.center_z_mm + up} +
                                   sectionFrame(s.yaw_rad).across * across;
    return arcLine(s, middle_mm, radius);
}

/// \brief The rim round one open end of the arc or bend `s`: `last` its far end (local +y, or
///   `bend_rad`), else its near one; `outer` the circle of its outer shell, else of its inner one.
std::optional<RopeAxis> openEndRim(StructurePrimitive const& s, bool last, bool outer,
                                   Vec3<double> const& far_mm, Vec3<double> const& owner_mm,
                                   Vec3<double> const& near_mm, double rope_radius_mm) {
    if (last ? s.end_joined : s.start_joined) return std::nullopt;
    bool const bend = s.kind == StructureKind::k_bend;
    if (bend && s.bend_rad >= k_closed_ring_rad) return std::nullopt;
    SectionFrame const frame = sectionFrame(s.yaw_rad + (bend && last ? s.bend_rad : 0.0));
    double const along = (last ? 0.5 : -0.5) * s.length_mm;
    Vec3<double> const offset = bend
                                    ? frame.across * s.bend_radius_mm
                                    : frame.along * along + Vec3<double>{0.0, 0.0, s.slope * along};
    PipeWall const wall = pipeWall(s);
    CircleArc const circle{Vec3<double>{s.center_x_mm, s.center_y_mm, s.center_z_mm} + offset,
                           {0.0, 0.0, -1.0},
                           frame.across,
                           outer ? wall.outer_mm : wall.inner_mm,
                           s.sweep_start_rad,
                           s.sweep_start_rad + std::min(s.sweep_rad, k_two_pi)};
    return circleTangent(circle, far_mm, owner_mm, near_mm, rope_radius_mm);
}

/// \brief The rim `feature` of the arc or bend `s`: 2 * end + shell of its sweep ends, 4 + 2 * end
///   + shell of its open ends.
std::optional<RopeAxis> pipeRim(StructurePrimitive const& s, std::uint8_t feature,
                                Vec3<double> const& far_mm, Vec3<double> const& owner_mm,
                                Vec3<double> const& near_mm, double rope_radius_mm) {
    if (feature > 7) return std::nullopt;
    bool const outer = feature % 2 == 1;
    bool const last = (feature / 2) % 2 == 1;
    auto const& rim = feature < 4 ? sweepEndRim : openEndRim;
    return rim(s, last, outer, far_mm, owner_mm, near_mm, rope_radius_mm);
}

/// \brief The radius of `axis` at the axial coordinate `z_mm`; negative beyond a cone's apex.
double radiusAt(RopeAxis const& axis, double z_mm) { return axis.radius_mm + axis.taper * z_mm; }

/// \brief Whether `axis` is a cone, not a cylinder.
bool isCone(RopeAxis const& axis) { return std::abs(axis.taper) >= k_least_taper; }

/// \brief The surface of a cone unrolled about its apex into a plane, where a taut rope is a
///   straight line.
struct UnrolledCone {
    double apex_mm = 0.0;    ///< The apex's axial coordinate.
    double slant = 0.0;      ///< Surface length per mm along the axis; its sign is the taper's.
    double steepness = 0.0;  ///< Unrolled angle per rad round the axis.
};

/// \pre `isCone(axis)`.
UnrolledCone unroll(RopeAxis const& axis) {
    double const slant = std::sqrt(1.0 + axis.taper * axis.taper);
    return {-axis.radius_mm / axis.taper, std::copysign(slant, axis.taper),
            std::abs(axis.taper) / slant};
}

/// \brief How far from the apex, along the surface, the axial coordinate `z_mm` lies; negative
///   beyond the apex.
double apexDistance(UnrolledCone const& cone, double z_mm) {
    return (z_mm - cone.apex_mm) * cone.slant;
}

/// \brief The axial coordinate where a straight line on the unrolled cone passes the angle
///   `theta_rad` from its start.
/// \pre 0 < `total_rad` < pi, the angle the line sees from the apex.
/// \detail The line runs from `start_mm` to `end_mm`, both distances from the apex.
double lineAxialAt(UnrolledCone const& cone, double start_mm, double end_mm, double total_rad,
                   double theta_rad) {
    double const from_apex =
        start_mm * end_mm * std::sin(total_rad) /
        (start_mm * std::sin(theta_rad) + end_mm * std::sin(total_rad - theta_rad));
    return cone.apex_mm + from_apex / cone.slant;
}

/// \brief The axial coordinate of a rope lying `wrapped_rad` round `axis` from `z_from_mm` to
///   `z_to_mm`, after the share `share` of its turn.
double wrappedAxialAt(RopeAxis const& axis, double wrapped_rad, double z_from_mm, double z_to_mm,
                      double share) {
    constexpr double k_degenerate_rad = 1e-9;
    double const even = z_from_mm + (z_to_mm - z_from_mm) * share;
    if (!isCone(axis)) return even;
    UnrolledCone const cone = unroll(axis);
    double const total = wrapped_rad * cone.steepness;
    if (total <= k_degenerate_rad || total >= std::numbers::pi) return even;
    return lineAxialAt(cone, apexDistance(cone, z_from_mm), apexDistance(cone, z_to_mm), total,
                       share * total);
}

/// \brief The axial coordinates of a pivot's two contacts.
struct ContactAxials {
    double far_mm = 0.0;
    double owner_mm = 0.0;
};

/// \brief One end of a rope against its axis: its axial coordinate and the length of its tangent to
///   the axis's surface.
struct TangentEnd {
    double axial_mm = 0.0;
    double tangent_mm = 0.0;
};

/// \brief The contacts of a taut rope `wrapped_rad` round a cylinder of `radius_mm`: the straight
///   line on the unrolled cylinder.
ContactAxials cylinderContacts(double radius_mm, double wrapped_rad, TangentEnd const& far_side,
                               TangentEnd const& owner_side) {
    double const planar = far_side.tangent_mm + radius_mm * wrapped_rad + owner_side.tangent_mm;
    double const dz = owner_side.axial_mm - far_side.axial_mm;
    if (planar == 0.0) return {far_side.axial_mm, far_side.axial_mm};
    return {far_side.axial_mm + dz * far_side.tangent_mm / planar,
            far_side.axial_mm + dz * (far_side.tangent_mm + radius_mm * wrapped_rad) / planar};
}

/// \brief The contacts of a taut rope `wrapped_rad` round the cone `axis`, or nullopt when no
///   straight line on the unrolled cone joins its ends: the short way leads over the apex.
/// \pre `isCone(axis)`.
std::optional<ContactAxials> coneContacts(RopeAxis const& axis, double wrapped_rad,
                                          TangentEnd const& far_side,
                                          TangentEnd const& owner_side) {
    UnrolledCone const cone = unroll(axis);
    double const along_far = apexDistance(cone, far_side.axial_mm);
    double const along_owner = apexDistance(cone, owner_side.axial_mm);
    double const far_mm = std::hypot(along_far, far_side.tangent_mm);
    double const owner_mm = std::hypot(along_owner, owner_side.tangent_mm);
    double const far_rad = std::atan2(far_side.tangent_mm, along_far);
    double const owner_rad = std::atan2(owner_side.tangent_mm, along_owner);
    double const wrap = wrapped_rad * cone.steepness;
    double const total = far_rad + wrap + owner_rad;
    if (total <= 0.0 || total >= std::numbers::pi) return std::nullopt;
    return ContactAxials{lineAxialAt(cone, far_mm, owner_mm, total, far_rad),
                         lineAxialAt(cone, far_mm, owner_mm, total, far_rad + wrap)};
}

}  // namespace

Vec3<Length> ropeOwnerEnd(PlayerState const& agent) {
    Vec3Point<ExactLength> const& feet = agent.live.body.position;
    return Vec3<Length>{feet.x, feet.y, feet.z} +
           Vec3<Length>{0.0 * mm, 0.0 * mm, suit::describe(agent.spawn.suit_type).height * 0.5};
}

double wrappedLength(RopeAxis const& axis, double wrapped_rad, double z_far_mm, double z_owner_mm) {
    if (!isCone(axis)) return std::hypot(axis.radius_mm * wrapped_rad, z_owner_mm - z_far_mm);
    UnrolledCone const cone = unroll(axis);
    double const far_mm = apexDistance(cone, z_far_mm);
    double const owner_mm = apexDistance(cone, z_owner_mm);
    double const half_turn = 0.5 * std::min(wrapped_rad * cone.steepness, std::numbers::pi);
    double const across = 2.0 * std::sin(half_turn) * std::sqrt(far_mm * owner_mm);
    return std::hypot(far_mm - owner_mm, across);
}

std::optional<RopeAxis> ropePivotAxis(StructurePrimitive const& structure, RopePivotKind kind,
                                      std::uint8_t feature, Vec3<double> const& far_side_mm,
                                      Vec3<double> const& owner_side_mm,
                                      Vec3<double> const& near_mm, double rope_radius_mm) {
    bool const pipe =
        structure.kind == StructureKind::k_arc || structure.kind == StructureKind::k_bend;
    if (kind == RopePivotKind::k_edge) {
        if (structure.kind == StructureKind::k_box) {
            return boxEdge(structure, feature, rope_radius_mm);
        }
        if (structure.kind == StructureKind::k_wedge) {
            return wedgeEdge(structure, feature, rope_radius_mm);
        }
        if (pipe) {
            return pipeRim(structure, feature, far_side_mm, owner_side_mm, near_mm, rope_radius_mm);
        }
        return std::nullopt;
    }
    if (kind != RopePivotKind::k_round || feature != 0) return std::nullopt;
    if (structure.kind == StructureKind::k_frustum) {
        return frustumSide(structure, rope_radius_mm);
    }
    if (structure.kind == StructureKind::k_sphere) {
        return sphereAxis(structure, far_side_mm, owner_side_mm, rope_radius_mm);
    }
    if (structure.kind == StructureKind::k_capsule) return capsuleSide(structure, rope_radius_mm);
    if (pipe) return pipeShell(structure, far_side_mm, owner_side_mm, near_mm, rope_radius_mm);
    return std::nullopt;
}

PivotSolution solvePivot(RopeAxis const& axis, int winding, double previous_wrapped_rad,
                         Vec3<double> const& far_side_mm, Vec3<double> const& owner_side_mm,
                         bool clamp_to_extent) {
    constexpr double k_degenerate_mm = 1e-9;
    Vec3<double> const& dir = axis.direction;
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
    auto const side = [&](Vec3<double> const& rel, double r) {
        double const q1 = dot(rel, e1);
        double const q2 = dot(rel, e2);
        double const d = std::max(std::hypot(q1, q2), std::abs(r));
        double const alpha =
            r != 0.0 ? std::acos(std::clamp(r / d, -1.0, 1.0)) : std::numbers::pi / 2;
        return Side{std::atan2(q2, q1), alpha, std::sqrt(std::max(0.0, d * d - r * r))};
    };
    Side const a = side(rel_a, radiusAt(axis, z_a));
    Side const p = side(rel_p, radiusAt(axis, z_p));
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

    TangentEnd const far_end{z_a, a.tangent};
    TangentEnd const owner_end{z_p, p.tangent};
    std::optional<ContactAxials> const contacts =
        isCone(axis) ? coneContacts(axis, wrapped, far_end, owner_end)
                     : cylinderContacts(axis.radius_mm, wrapped, far_end, owner_end);
    if (!contacts.has_value()) return PivotSolution{};
    double z_ta = contacts->far_mm;
    double z_tp = contacts->owner_mm;
    bool const inside_extent = z_ta >= axis.extent_min_mm && z_ta <= axis.extent_max_mm &&
                               z_tp >= axis.extent_min_mm && z_tp <= axis.extent_max_mm;
    if (clamp_to_extent) {
        z_ta = std::clamp(z_ta, axis.extent_min_mm, axis.extent_max_mm);
        z_tp = std::clamp(z_tp, axis.extent_min_mm, axis.extent_max_mm);
    }
    auto const contact = [&](double z, double tau) {
        return axis.origin_mm + dir * z +
               (e1 * std::cos(tau) + e2 * std::sin(tau)) * radiusAt(axis, z);
    };

    PivotSolution solution;
    solution.far_point_mm = contact(z_ta, tau_a);
    solution.owner_point_mm = contact(z_tp, tau_p);
    solution.wrapped_rad = wrapped;
    solution.arc_length_mm = wrappedLength(axis, wrapped, z_ta, z_tp);
    solution.path_length_mm = length(far_side_mm - solution.far_point_mm) + solution.arc_length_mm +
                              length(solution.owner_point_mm - owner_side_mm);
    solution.holds = wrapped > 0.0 && (clamp_to_extent || inside_extent);
    solution.clamped = clamp_to_extent && !inside_extent;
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
                                 far_neighbour, owner_neighbour, owner_point, rope_radius_mm);
        }
        bool const distinct = length(far_point - owner_point) > 0.0;
        if (!axis.has_value()) {
            path.length_mm += length(far_point - owner_point);
        } else {
            double const wrapped = static_cast<double>(pivot.wrapped_urad) * 1e-6;
            double const z_owner = dot(owner_point - axis->origin_mm, axis->direction);
            double const z_far = dot(far_point - axis->origin_mm, axis->direction);
            path.length_mm += wrappedLength(*axis, wrapped, z_far, z_owner);
            if (pivot.kind == RopePivotKind::k_round ||
                axis->radius_mm > k_lip_rope_radii * rope_radius_mm) {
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
                    double const z = wrappedAxialAt(*axis, wrapped, z_owner, z_far, s);
                    path.points_mm.push_back(axis->origin_mm + axis->direction * z +
                                             (e1 * std::cos(angle) + e2 * std::sin(angle)) *
                                                 radiusAt(*axis, z));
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
