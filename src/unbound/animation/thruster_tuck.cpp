/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/animation/thruster_tuck.hpp"

#include <algorithm>
#include <cmath>
#include <span>

#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/suit_thrusters.hpp"

namespace unbound {

namespace {

/// \brief `v` in millimetres as a double.
double mmOf(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }

/// \brief `o` as a point in millimetres (right, forward, up).
Vec3<double> pointOf(FrameOffsetMm const& o) {
    return {mmOf(o.right), mmOf(o.forward), mmOf(o.up)};
}

/// \brief `p` turned by `phi` about the right axis through `hip`, a point below it swinging
///   forward for `phi > 0`, unrounded.
Vec3<double> turnedAboutHip(Vec3<double> const& p, Vec3<double> const& hip, double phi) {
    double const f = p.y - hip.y;
    double const u = p.z - hip.z;
    double const c = std::cos(phi);
    double const s = std::sin(phi);
    return {p.x, hip.y + (f * c) - (u * s), hip.z + (f * s) + (u * c)};
}

/// \brief `p` rounded to whole millimetres.
FrameOffsetMm roundedOffset(Vec3<double> const& p) {
    return {.right = static_cast<I32>(std::lround(p.x)) * mm,
            .forward = static_cast<I32>(std::lround(p.y)) * mm,
            .up = static_cast<I32>(std::lround(p.z)) * mm};
}

/// \brief `o` moved by `shift` mm, rounded to whole millimetres.
FrameOffsetMm shiftedOffset(FrameOffsetMm const& o, Vec3<double> const& shift) {
    return roundedOffset(pointOf(o) + shift);
}

}  // namespace

ThrusterTuckedBody thrusterTuckedBody(suit::SuitType suit, double phi) {
    std::span<BodyPart const> const rest_parts = suitBody(suit);
    std::span<ThrusterGeometry const> const rest_pods = suitThrusters(suit);
    ThrusterTuckedBody tucked{.parts = {rest_parts.begin(), rest_parts.end()},
                              .pods = {rest_pods.begin(), rest_pods.end()}};
    if (phi == 0.0) return tucked;
    for (BodySide const side : {BodySide::k_left, BodySide::k_right}) {
        auto const find = [&](BodyPartKind kind) {
            return std::ranges::find_if(
                rest_parts, [&](BodyPart const& p) { return p.kind == kind && p.side == side; });
        };
        Vec3<double> const hip = pointOf(find(BodyPartKind::k_hip_joint)->a);
        Vec3<double> const knee = pointOf(find(BodyPartKind::k_knee_joint)->a);
        Vec3<double> const shift = turnedAboutHip(knee, hip, phi) - knee;
        for (BodyPart& part : tucked.parts) {
            if (part.side != side) continue;
            switch (part.kind) {
                case BodyPartKind::k_thigh:
                case BodyPartKind::k_knee_joint:
                    part.a = roundedOffset(turnedAboutHip(pointOf(part.a), hip, phi));
                    part.b = roundedOffset(turnedAboutHip(pointOf(part.b), hip, phi));
                    break;
                case BodyPartKind::k_shin:
                case BodyPartKind::k_ankle_joint:
                case BodyPartKind::k_foot:
                    part.a = shiftedOffset(part.a, shift);
                    part.b = shiftedOffset(part.b, shift);
                    break;
                default:
                    break;
            }
        }
        ThrusterSide const pod_side =
            side == BodySide::k_left ? ThrusterSide::k_left : ThrusterSide::k_right;
        for (ThrusterGeometry& pod : tucked.pods) {
            bool const foot =
                pod.role == ThrusterRole::k_heel_outer || pod.role == ThrusterRole::k_heel_inner;
            if (foot && pod.side == pod_side) pod.center = shiftedOffset(pod.center, shift);
        }
    }
    return tucked;
}

}  // namespace unbound
