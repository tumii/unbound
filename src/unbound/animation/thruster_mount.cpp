#include "src/unbound/animation/thruster_mount.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

#include "src/unbound/animation/weapon_parts.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/units.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/anatomy.hpp"
#include "unbound/modelling/suit/body_solid.hpp"

namespace unbound {

namespace {

using V = Vec3<double>;

/// \brief `v` in millimetres.
double mmOf(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }

/// \brief `o` as `(right, forward, up)` millimetres.
V pointOf(FrameOffsetMm const& o) { return {mmOf(o.right), mmOf(o.forward), mmOf(o.up)}; }

/// \brief `v` as an array.
std::array<double, 3> toArray(V const& v) { return {v.x, v.y, v.z}; }

/// \brief The index in `parts` of the part `kind` on `side`.
std::size_t partIndex(std::span<BodyPart const> parts, BodyPartKind kind, BodySide side) {
    for (std::size_t i = 0; i < parts.size(); ++i) {
        if (parts[i].kind == kind && parts[i].side == side) return i;
    }
    return 0;
}

/// \brief The exact signed distance from 2D point `q` (`q[0] >= 0`) to the solid of revolution
///   about the `x = 0` axis whose half profile is the simple polygon `polygon`: edges lying on the
///   axis bound the profile but are not surface.
template <std::size_t N>
double polygonDistance(std::array<std::array<double, 2>, N> const& polygon,
                       std::array<double, 2> const& q) {
    double best = std::numeric_limits<double>::infinity();
    bool inside = false;
    for (std::size_t i = 0, j = N - 1; i < N; j = i++) {
        std::array<double, 2> const& a = polygon[j];
        std::array<double, 2> const& b = polygon[i];
        double const ex = b[0] - a[0];
        double const ey = b[1] - a[1];
        double const wx = q[0] - a[0];
        double const wy = q[1] - a[1];
        double const t = std::clamp(((wx * ex) + (wy * ey)) / ((ex * ex) + (ey * ey)), 0.0, 1.0);
        if (a[0] != 0.0 || b[0] != 0.0) {
            best = std::min(best, std::hypot(wx - (ex * t), wy - (ey * t)));
        }
        bool const crosses = (a[1] > q[1]) != (b[1] > q[1]);
        if (crosses && q[0] < a[0] + ((q[1] - a[1]) * ex / ey)) inside = !inside;
    }
    return inside ? -best : best;
}

}  // namespace

ThrusterCandidate suitThrusterCandidate(suit::SuitType suit) {
    SuitGeometryInputs const& in = k_suit_geometry_inputs[toUnderlying(suit)];
    return ThrusterCandidate{.body = in.body_proportions, .layout = in.thrusters};
}

std::vector<ThrusterStalk> thrusterStalks(suit::SuitType suit) {
    BodyProportions const& body = suitGeometry(suit).body_proportions;
    std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
    std::vector<ThrusterStalk> stalks;
    stalks.reserve(pods.size());
    for (std::size_t i = 0; i < pods.size(); ++i) {
        ThrusterGeometry const& pod = pods[i];
        V const from = pointOf(pod.center);
        double const sign = from.x < 0.0 ? -1.0 : 1.0;
        V to{0.0, 0.0, from.z};
        switch (pod.role) {
            case ThrusterRole::k_shoulder:
                to = {sign * mmOf(body.shoulder_half_width), 0.0, mmOf(body.shoulder_up)};
                break;
            case ThrusterRole::k_foot_rear:
            case ThrusterRole::k_foot_outer:
                to = {sign * mmOf(body.hip_half_width), 0.0, from.z};
                break;
            case ThrusterRole::k_main_lower:
            case ThrusterRole::k_main_upper:
            case ThrusterRole::k_main_lower_outer:
            case ThrusterRole::k_main_rear:
            case ThrusterRole::k_waist:
                break;
        }
        stalks.push_back(
            ThrusterStalk{.pod = i,
                          .from = toArray(from),
                          .to = toArray(to),
                          .radius_mm = k_thruster_stalk_radius_share * mmOf(pod.radius)});
    }
    return stalks;
}

std::vector<ArmSocket> armSockets(suit::SuitType suit) {
    SuitGeometry const& geometry = suitGeometry(suit);
    std::vector<ArmSocket> sockets{ArmSocket{
        .root = toArray(pointOf(geometry.arm.root)),
        .joint_radius_mm = mmOf(geometry.arm.segment_radius) * k_arm_elbow_joint_radius_scale}};
    CarrierArmGeometry const& large = geometry.carriers.large_arm;
    if (large.segment_count > 0) {
        sockets.push_back(ArmSocket{
            .root = toArray(pointOf(large.root)),
            .joint_radius_mm = mmOf(large.segment_radius) * k_arm_elbow_joint_radius_scale});
    }
    return sockets;
}

double armSocketOutsideMm(ArmSocket const& socket, double r, double f, double u) {
    double const j = socket.joint_radius_mm;
    auto const depth = [&](std::size_t k) { return -k_socket_depth_share[k] * j; };
    auto const radius = [&](std::size_t k) {
        return (k_socket_radius_share[k] * j) + k_socket_radius_extra_mm[k];
    };
    std::array<std::array<double, 2>, 5> const profile{{
        {0.0, depth(0)},
        {radius(0), depth(0)},
        {radius(1), depth(1)},
        {radius(2), depth(2)},
        {0.0, depth(2)},
    }};
    double const radial = std::hypot(r - socket.root[0], f - (socket.root[1] + k_socket_sink_mm));
    return polygonDistance(profile, {radial, u - socket.root[2]});
}

BodyPart integratedPackPart(BodyProportions const& body) {
    std::array<BodyPart, k_body_part_max> const parts = buildBody(body);
    BodyPart pack = parts[partIndex(parts, BodyPartKind::k_backpack, BodySide::k_center)];
    MilliMeterI32 const wanted = drawnInflation(BodyPartKind::k_chest, body.inflation) + 1 * mm;
    MilliMeterI32 const half_move = (wanted + 1 * mm) / 2;
    pack.a.forward += half_move;
    pack.half_extents.forward += half_move;
    return pack;
}

BodyPart integratedPackPart(suit::SuitType suit) {
    return integratedPackPart(suitGeometry(suit).body_proportions);
}

double packBlendMm(suit::SuitType suit) {
    return k_pack_blend_share * mmOf(drawnInflation(BodyPartKind::k_chest,
                                                    suitGeometry(suit).body_proportions.inflation));
}

double chestBaseOutsideMm(suit::SuitType suit, BodyProportions const& body, double r, double f,
                          double u) {
    std::span<BodyPart const> const core = suitCoreBody(suit);
    double const chest = undersuitOutsideMm(
        suit, partIndex(core, BodyPartKind::k_chest, BodySide::k_center), r, f, u);
    double const pack = bodyPartOutsideMm(integratedPackPart(body), r, f, u);
    double const k = packBlendMm(suit);
    if (k <= 0.0) return std::min(chest, pack);
    double const h = std::max(k - std::fabs(chest - pack), 0.0);
    return std::min(chest, pack) - ((h * h) / (4.0 * k));
}

double chestBaseOutsideMm(suit::SuitType suit, double r, double f, double u) {
    return chestBaseOutsideMm(suit, suitGeometry(suit).body_proportions, r, f, u);
}

}  // namespace unbound
