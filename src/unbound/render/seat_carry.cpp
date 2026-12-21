/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/seat_carry.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <span>

#include "src/unbound/render/female_form.hpp"
#include "src/unbound/render/seat_form.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/female_body.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

namespace unbound::render3d {

namespace {

/// \brief `v` in millimetres.
double mmOf(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }

/// \brief `t²(3 - 2t)` of `t` clamped to [0, 1].
double smoothStep(double t) {
    double const c = std::clamp(t, 0.0, 1.0);
    return c * c * (3.0 - (2.0 * c));
}

/// \brief The right part of `kind` in `body`.
/// \pre `body` holds one.
BodyPart const& rightPart(std::span<BodyPart const> body, BodyPartKind kind) {
    return *std::ranges::find_if(body, [&](BodyPart const& part) {
        return part.kind == kind && part.side == BodySide::k_right;
    });
}

/// \brief The posed `k_thigh` part of `side` in `poses`.
/// \pre `poses` holds one.
BodyPartPose const& thighPose(BodyPartPoses const& poses, BodySide side) {
    std::span<BodyPartPose const> const parts(poses.parts.data(), poses.count);
    return *std::ranges::find_if(parts, [&](BodyPartPose const& part) {
        return part.kind == BodyPartKind::k_thigh && part.side == side;
    });
}

/// \brief The carry frame of thigh pose `thigh`, `d` the pelvis joint minus the thigh joint.
CarryFrame carryOf(BodyPartPose const& thigh, FrameOffsetMm const& d) {
    unbound::Vec3<double> const offset_mm = (thigh.frame_right * mmOf(d.right)) +
                                            (thigh.frame_forward * mmOf(d.forward)) +
                                            (thigh.frame_up * mmOf(d.up));
    unbound::Vec3<Length> const offset{offset_mm.x * mm, offset_mm.y * mm, offset_mm.z * mm};
    return CarryFrame{.origin = thigh.frame_origin + offset,
                      .right = thigh.frame_right,
                      .up = thigh.frame_up,
                      .forward = thigh.frame_forward};
}

}  // namespace

double seatCarryWeight(suit::SuitType suit, Gender gender, double right, double forward,
                       double up) {
    std::span<BodyPart const> const body = genderCoreBody(suit, gender);
    BodyPart const& hip = rightPart(body, BodyPartKind::k_hip_joint);
    BodyPart const& thigh = rightPart(body, BodyPartKind::k_thigh);
    std::array<double, 3> center{};
    std::array<double, 3> radii{};
    if (gender == Gender::k_female) {
        EggForm const glute = femaleGluteForm(suit);
        center = glute.center;
        radii = glute.radii;
    } else {
        SeatForm const glute = seatForm(suit);
        center = glute.center;
        radii = glute.radii;
    }
    double const side = std::abs(right);
    double const hip_forward = mmOf(hip.a.forward);
    double const outside = bodyPartOutsideMm(thigh, side, forward, up);
    double const reach = smoothStep(1.0 - (std::max(outside, 0.0) / (2.0 * radii[2])));
    double const across = smoothStep(2.0 * side / center[0]);
    double const behind = smoothStep(2.0 * (hip_forward - forward) / (hip_forward - center[1]));
    return reach * across * behind;
}

void bakeSeatCarry(EntityMeshData& pelvis_mesh, suit::SuitType suit, Gender gender) {
    FrameOffsetMm const& joint = suitSkeleton(suit).joint[toUnderlying(Bone::k_pelvis)];
    double const joint_right = mmOf(joint.right);
    double const joint_forward = mmOf(joint.forward);
    double const joint_up = mmOf(joint.up);
    for (EntityVertex& vertex : pelvis_mesh.vertices) {
        double const x = vertex.position[0];
        double const y = vertex.position[1];
        double const z = vertex.position[2];
        double const weight =
            seatCarryWeight(suit, gender, joint_right + x, joint_forward + z, joint_up + y);
        vertex.tone = blendTone(vertex.tone, weight, x < 0.0);
    }
}

SeatCarry seatCarryFrames(suit::SuitType suit, BodyPartPoses const& poses) {
    Skeleton const& skeleton = suitSkeleton(suit);
    FrameOffsetMm const& pelvis = skeleton.joint[toUnderlying(Bone::k_pelvis)];
    auto const carry_of = [&](BodySide side, Bone bone) {
        FrameOffsetMm const& thigh = skeleton.joint[toUnderlying(bone)];
        FrameOffsetMm const d{.right = pelvis.right - thigh.right,
                              .forward = pelvis.forward - thigh.forward,
                              .up = pelvis.up - thigh.up};
        return carryOf(thighPose(poses, side), d);
    };
    return SeatCarry{.right = carry_of(BodySide::k_right, Bone::k_right_thigh),
                     .left = carry_of(BodySide::k_left, Bone::k_left_thigh)};
}

}  // namespace unbound::render3d
