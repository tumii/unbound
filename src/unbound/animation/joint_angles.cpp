/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/animation/joint_angles.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "src/unbound/animation/body_motion.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/kinematics/look_rig.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

namespace unbound {

namespace {

/// \brief Radians per degree.
constexpr double k_rad_per_deg = std::numbers::pi / 180.0;

/// \brief The tolerance of `trunk_consistent` (radians, or a difference of unit axes).
constexpr double k_trunk_tolerance = 1e-6;

/// \brief The least `1 + dot(u0, u)` `limbBend` divides by, so a `u` at the roll reference's
///   antipode (outside the precondition) still gives a finite result.
constexpr double k_reference_floor = 1e-300;

/// \brief `j[to] - j[from]` of `skeleton` as a `FrameOffsetMm`.
FrameOffsetMm jointOffset(Skeleton const& skeleton, Bone from, Bone to) {
    FrameOffsetMm const a = skeleton.joint[toUnderlying(from)];
    FrameOffsetMm const b = skeleton.joint[toUnderlying(to)];
    return FrameOffsetMm{
        .right = b.right - a.right, .forward = b.forward - a.forward, .up = b.up - a.up};
}

/// \brief The length of `o` in mm.
double offsetLengthMm(FrameOffsetMm o) {
    auto const mm_of = [](MilliMeterI32 v) {
        return static_cast<double>(v.numerical_value_in(mm));
    };
    return std::sqrt((mm_of(o.right) * mm_of(o.right)) + (mm_of(o.forward) * mm_of(o.forward)) +
                     (mm_of(o.up) * mm_of(o.up)));
}

/// \brief The signed pitch of `child` relative to `parent` about the parent's `right`: the angle
///   from `parent.up` to `child.up`, positive toward `parent.forward`.
double relativePitch(BoneFrame const& parent, BoneFrame const& child) {
    return std::atan2(dot(child.up, parent.forward), dot(child.up, parent.up));
}

/// \brief Whether `a` and `b` differ by at most `k_trunk_tolerance`.
bool near(Vec3<double> const& a, Vec3<double> const& b) {
    return magnitude(a - b) <= k_trunk_tolerance;
}

/// \brief The direction from `from` to `to` in `parent`'s axes, the `right` component negated
///   when `left`.
Vec3<double> localDirection(BoneFrame const& parent, Vec3<Length> const& from,
                            Vec3<Length> const& to, bool left) {
    Vec3<double> const d = normalized(to - from);
    double const side = left ? -1.0 : 1.0;
    return Vec3<double>{side * dot(d, parent.right), dot(d, parent.forward), dot(d, parent.up)};
}

}  // namespace

std::array<double, 2> limbRestLengthsMm(suit::SuitType suit, Limb limb) {
    Skeleton const& skeleton = suitSkeleton(suit);
    LimbBones const bones = limbBones(limb);
    return {offsetLengthMm(jointOffset(skeleton, bones.first, bones.second)),
            offsetLengthMm(jointOffset(skeleton, bones.second, bones.end))};
}

Vec3<double> lateralDirection(double theta, double alpha, Vec3<double> const& right,
                              Vec3<double> const& forward, Vec3<double> const& up) {
    double const t = theta * k_rad_per_deg;
    double const a = alpha * k_rad_per_deg;
    double const s = std::sin(t);
    return right * std::cos(t) + (forward * std::sin(a) - up * std::cos(a)) * s;
}

std::array<double, 2> lateralCoordinates(Vec3<double> const& local) {
    double const theta = std::acos(std::clamp(local.x, -1.0, 1.0)) / k_rad_per_deg;
    double alpha = std::atan2(local.y, -local.z) / k_rad_per_deg;
    if (alpha >= 180.0) alpha -= 360.0;
    return {theta, alpha};
}

JointAngles jointAngles([[maybe_unused]] suit::SuitType suit, SkeletonPose const& pose) {
    BoneFrame const& pelvis = pose.bones[toUnderlying(Bone::k_pelvis)];
    BoneFrame const& abdomen = pose.bones[toUnderlying(Bone::k_abdomen)];
    BoneFrame const& chest = pose.bones[toUnderlying(Bone::k_chest)];
    BoneFrame const& neck = pose.bones[toUnderlying(Bone::k_neck)];
    BoneFrame const& head = pose.bones[toUnderlying(Bone::k_head)];
    JointAngles angles{};
    angles.trunk.torso_pitch = relativePitch(pelvis, chest);
    angles.trunk.head_pitch =
        std::atan2(dot(head.forward, chest.up), dot(head.forward, chest.forward));
    double const abdomen_pitch = relativePitch(pelvis, abdomen);
    angles.trunk_consistent =
        std::fabs(abdomen_pitch - (angles.trunk.torso_pitch * k_waist_abdomen_share)) <=
            k_trunk_tolerance &&
        near(abdomen.right, pelvis.right) && near(chest.right, abdomen.right) &&
        near(head.right, chest.right) && near(neck.right, chest.right) &&
        std::fabs(std::atan2(dot(neck.forward, chest.up), dot(neck.forward, chest.forward)) -
                  lookNeckPitch(angles.trunk.head_pitch)) <= k_trunk_tolerance;
    for (std::size_t i = 0; i < k_limb_count; ++i) {
        Limb const limb = static_cast<Limb>(i);
        LimbBones const bones = limbBones(limb);
        BoneFrame const& parent = pose.bones[toUnderlying(bones.parent)];
        Vec3<Length> const& j0 = pose.bones[toUnderlying(bones.first)].origin;
        Vec3<Length> const& j1 = pose.bones[toUnderlying(bones.second)].origin;
        Vec3<Length> const& j2 = pose.bones[toUnderlying(bones.end)].origin;
        bool const left = isLeftLimb(limb);
        std::array<double, 2> const u = lateralCoordinates(localDirection(parent, j0, j1, left));
        std::array<double, 2> const v = lateralCoordinates(localDirection(parent, j1, j2, left));
        angles.limbs[i] =
            LimbDirections{.theta_u = u[0], .alpha_u = u[1], .theta_v = v[0], .alpha_v = v[1]};
    }
    return angles;
}

LimbBend limbBend(LimbKind kind, LimbDirections const& d) {
    Vec3<double> const right{1.0, 0.0, 0.0};
    Vec3<double> const forward{0.0, 1.0, 0.0};
    Vec3<double> const up{0.0, 0.0, 1.0};
    Vec3<double> const u = lateralDirection(d.theta_u, d.alpha_u, right, forward, up);
    Vec3<double> const v = lateralDirection(d.theta_v, d.alpha_v, right, forward, up);
    LimbBend bend{.phi = std::acos(std::clamp(dot(u, v), -1.0, 1.0)) / k_rad_per_deg,
                  .psi = std::nullopt};
    Vec3<double> const normal = cross(u, v);
    if (magnitude(normal) < k_limb_straight_sine) return bend;
    Vec3<double> const n = normalized(normal);
    SphericalDirection const reference = rollReference(kind);
    Vec3<double> const u0 = lateralDirection(reference.theta, reference.alpha, right, forward, up);
    double const c = dot(u0, u);
    Vec3<double> const k = cross(u0, u);
    double const over = std::max(1.0 + c, k_reference_floor);
    Vec3<double> const n_ref = (right * c) + cross(k, right) + (k * (dot(k, right) / over));
    double psi = std::atan2(dot(u, cross(n_ref, n)), dot(n_ref, n)) / k_rad_per_deg;
    if (psi <= -180.0) psi += 360.0;
    bend.psi = psi;
    return bend;
}

std::array<Vec3<Length>, 2> limbJointsFrom(suit::SuitType suit, Limb limb, BoneFrame const& parent,
                                           LimbDirections const& d) {
    LimbBones const bones = limbBones(limb);
    Skeleton const& skeleton = suitSkeleton(suit);
    std::array<double, 2> const lengths = limbRestLengthsMm(suit, limb);
    Vec3<double> const right = isLeftLimb(limb) ? -parent.right : parent.right;
    Vec3<Length> const shoulder =
        bonePoint(parent, jointOffset(skeleton, bones.parent, bones.first));
    Vec3<double> const u = lateralDirection(d.theta_u, d.alpha_u, right, parent.forward, parent.up);
    Vec3<double> const v = lateralDirection(d.theta_v, d.alpha_v, right, parent.forward, parent.up);
    Vec3<Length> const elbow = shoulder + u * (lengths[0] * mm);
    return {elbow, elbow + v * (lengths[1] * mm)};
}

}  // namespace unbound
