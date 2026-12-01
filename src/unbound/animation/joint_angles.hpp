/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <optional>

#include "src/unbound/animation/skeleton_frame.hpp"
#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/modelling/suit/skeleton.hpp"

// The joint-angle model of a posed skeleton: the trunk's two
// driven angles and each limb's two segment directions in its parent bone's frame, the way back
// from directions to joints, and a limb's derived bend and roll. Presentation only; no simulation
// code reads it.
namespace unbound {

/// \brief The trunk's two driven angles (radians): `torso_pitch` the chest's pitch relative to the
///   pelvis (positive bending forward, `BodyMotion::torso_pitch`), `head_pitch` the head's relative
///   to the chest (positive looking up, `BodyMotion::head_pitch`).
struct TrunkAngles {
    double torso_pitch = 0.0;
    double head_pitch = 0.0;
    constexpr bool operator==(TrunkAngles const&) const = default;
};

/// \brief A limb's two segment directions in its parent bone's frame, as spherical coordinates
///   about the lateral axis (degrees): `theta_*` the angle from `+right` in `[0, 180]`, `alpha_*`
///   the azimuth (0 down, 90 forward, -180 up, -90 back) in `[-180, 180)`. `u` is the upper segment
///   (shoulder to elbow, hip to knee), `v` the lower (elbow to wrist, knee to ankle). A left limb's
///   values are those of its mirror image (`right` negated), so equal values mean mirror poses.
struct LimbDirections {
    double theta_u = 0.0;
    double alpha_u = 0.0;
    double theta_v = 0.0;
    double alpha_v = 0.0;
    constexpr bool operator==(LimbDirections const&) const = default;
};

/// \brief The four limbs, in this order.
enum class Limb : U8 { k_left_arm, k_right_arm, k_left_leg, k_right_leg };

/// \brief The two limb kinds: arms (parent: the chest) and legs (parent: the pelvis). Each has one
///   joint-limit tree per suit (`joint_limits.hpp`).
enum class LimbKind : U8 { k_arm, k_leg };

/// \brief Number of limbs (`Limb` values).
inline constexpr std::size_t k_limb_count = 4;

/// \brief A pose's joint angles. `trunk_consistent` is false when the pose's trunk is not one
///   `torsoSkeletonPose` produces (see `jointAngles`); `trunk` is then still filled from the chest
///   and head pitches. `limbs` is indexed by `Limb`.
struct JointAngles {
    TrunkAngles trunk;
    std::array<LimbDirections, k_limb_count> limbs;
    bool trunk_consistent;
};

/// \brief The bones of one limb: `parent` (the chest for an arm, the pelvis for a leg), `first`
///   (upper arm or thigh; its origin is the shoulder or hip), `second` (forearm or shin; the elbow
///   or knee), `end` (hand or foot; the wrist or ankle).
struct LimbBones {
    Bone parent;
    Bone first;
    Bone second;
    Bone end;
    constexpr bool operator==(LimbBones const&) const = default;
};

/// \brief The bones of `limb`: arms `{k_chest, upper arm, forearm, hand}`, legs `{k_pelvis, thigh,
///   shin, foot}`, of that side. Pure.
/// \pre `limb` is one of the four `Limb` values.
[[nodiscard]] constexpr LimbBones limbBones(Limb limb) {
    switch (limb) {
        case Limb::k_left_arm:
            return {Bone::k_chest, Bone::k_left_upper_arm, Bone::k_left_forearm, Bone::k_left_hand};
        case Limb::k_right_arm:
            return {Bone::k_chest, Bone::k_right_upper_arm, Bone::k_right_forearm,
                    Bone::k_right_hand};
        case Limb::k_left_leg:
            return {Bone::k_pelvis, Bone::k_left_thigh, Bone::k_left_shin, Bone::k_left_foot};
        case Limb::k_right_leg:
            break;
    }
    return {Bone::k_pelvis, Bone::k_right_thigh, Bone::k_right_shin, Bone::k_right_foot};
}

/// \brief Whether `limb` is a left limb (`k_left_arm`, `k_left_leg`). Pure.
[[nodiscard]] constexpr bool isLeftLimb(Limb limb) {
    return limb == Limb::k_left_arm || limb == Limb::k_left_leg;
}

/// \brief Whether `limb` is an arm (`k_left_arm`, `k_right_arm`). Pure.
[[nodiscard]] constexpr bool isArm(Limb limb) {
    return limb == Limb::k_left_arm || limb == Limb::k_right_arm;
}

/// \brief The rest lengths of `limb`'s two segments for `suit` (mm): `[0]` the distance between
///   the rest joints of `limbBones(limb).first` and `.second` of `suitSkeleton(suit)`, `[1]` the
///   distance between those of `.second` and `.end`. Equal for the two sides. Pure.
/// \pre `suit` valid.
[[nodiscard]] std::array<double, 2> limbRestLengthsMm(suit::SuitType suit, Limb limb);

/// \brief The unit direction of spherical coordinates `(theta, alpha)` (degrees) in a frame with
///   axes `right`, `forward`, `up`: `cos θ right + sin θ (sin α forward - cos α up)`. Unit when the
///   axes are orthonormal; periodic in `alpha` with period 360. Pure.
[[nodiscard]] Vec3<double> lateralDirection(double theta, double alpha, Vec3<double> const& right,
                                            Vec3<double> const& forward, Vec3<double> const& up);

/// \brief The spherical coordinates (degrees) of the unit direction whose components along a
///   frame's `right`, `forward`, `up` are `local.x`, `local.y`, `local.z`: the inverse of
///   `lateralDirection`, `theta = acos(clamp(local.x, -1, 1))` in `[0, 180]`, `alpha =
///   atan2(local.y, -local.z)` mapped into `[-180, 180)` (an `atan2` of 180 becomes -180). At the
///   poles (`local.y == local.z == 0`) `alpha` is `atan2(0, -local.z)`, which is 0 or -180. Pure.
/// \pre `local` unit within rounding.
[[nodiscard]] std::array<double, 2> lateralCoordinates(Vec3<double> const& local);

/// \brief The joint angles of `pose` for `suit`.
/// \pre `suit` valid; every frame of `pose` orthonormal; every limb segment longer than 1e-9 mm.
/// \detail Trunk, with `P`, `A`, `C`, `N`, `H` the pelvis, abdomen, chest, neck and head bones:
///   `torso_pitch = atan2(dot(C.up, P.forward), dot(C.up, P.up))`, the signed angle about the
///   pelvis's `right` from the pelvis's `up` to the chest's `up`; `head_pitch =
///   atan2(dot(H.forward, C.up), dot(H.forward, C.forward))`, the signed angle about the chest's
///   `right` from the chest's `forward` to the head's `forward`, positive when it tilts toward
///   `up`. `trunk_consistent` iff, within 1e-6 (radians, or the difference of unit axes), the
///   abdomen's pitch relative to the pelvis (`atan2(dot(A.up, P.forward), dot(A.up, P.up))`) is
///   `torso_pitch * k_waist_abdomen_share`, `|A.right - P.right|`, `|C.right - A.right|` and
///   `|H.right - C.right|` are at most 1e-6 (the abdomen-pelvis, chest-abdomen and head-chest
///   relative rotations are pure rotations about the parent's `right`: no yaw or roll), and the
///   neck is the chest's frame pitched about the chest's `right` by
///   `lookNeckPitch(head_pitch)` (kinematics/look_rig.hpp): `|N.right - C.right| <= 1e-6` and
///   `|atan2(dot(N.forward, C.up), dot(N.forward, C.forward)) - lookNeckPitch(head_pitch)| <=
///   1e-6`, with `head_pitch` the value extracted above. Limbs: with `B = limbBones(limb)`,
///   `u = unit(origin(B.second) - origin(B.first))` and `v = unit(origin(B.end) -
///   origin(B.second))`, each expressed in the parent bone's axes (`(dot(d, right), dot(d,
///   forward), dot(d, up))`, the first component negated for a left limb) and converted by
///   `lateralCoordinates`. Only directions are read: the shoulder's or hip's place on its parent
///   and the segment lengths do not enter.
///   For every pose `torsoSkeletonPose` or `posedSkeleton` returns for a motion whose
///   `neck_pitch` is `lookNeckPitch` of its `head_pitch` (every motion `applyLookPose` and
///   `approachBodyMotion` produce), `trunk_consistent` is true and `trunk` equals the motion's
///   `torso_pitch` and `head_pitch` within 1e-9; for a `neck_pitch` further than 1e-6 from that
///   rule it is false and `trunk` is still those two values. Rotating or translating the whole
///   pose rigidly changes nothing (within rounding). The result does not depend on `suit`. Pure.
[[nodiscard]] JointAngles jointAngles(suit::SuitType suit, SkeletonPose const& pose);

/// \brief The limb's derived bend `phi` (degrees, `[0, 180]`) and roll `psi` (degrees, `(-180,
///   180]`; `nullopt` when `sin phi < k_limb_straight_sine`).
struct LimbBend {
    double phi;
    std::optional<double> psi;
};

/// \brief A direction as spherical coordinates about the lateral axis (degrees), the convention
///   of `LimbDirections` and `lateralDirection`: `theta` from `+right`, `alpha` the azimuth.
struct SphericalDirection {
    double theta;
    double alpha;
    constexpr bool operator==(SphericalDirection const&) const = default;
};

/// \brief The arm's roll reference direction (forward, 20 degrees below horizontal): the antipode
///   of the centre of the arm's excluded `alpha_u` band (-160 to -60), so the reference's one
///   singular direction `(90, -110)` lies outside the arm's anatomy domain.
inline constexpr SphericalDirection k_arm_roll_reference{.theta = 90.0, .alpha = 70.0};

/// \brief The leg's roll reference direction (straight down, the leg's rest direction); its
///   antipode, straight up, lies outside the leg's anatomy domain.
inline constexpr SphericalDirection k_leg_roll_reference{.theta = 90.0, .alpha = 0.0};

/// \brief `k_arm_roll_reference` for `LimbKind::k_arm`, `k_leg_roll_reference` for
///   `LimbKind::k_leg`. Pure.
[[nodiscard]] constexpr SphericalDirection rollReference(LimbKind kind) {
    return kind == LimbKind::k_arm ? k_arm_roll_reference : k_leg_roll_reference;
}

/// \brief The bend and roll of a `kind` limb with directions `d`, computed in the limb's own
/// (mirrored) parent
///   coordinates `(right, forward, up) = (x, y, z)`.
/// \pre every field of `d` finite; `u` is not the antipode of `rollReference(kind)` (within 1e-9
///   rad). Outside the precondition the result is still finite, but `psi` is arbitrary.
/// \detail `u`, `v` from `lateralDirection` with the unit axes; `phi = acos(clamp(dot(u, v), -1,
///   1))` in degrees, `[0, 180]`. `psi` is `nullopt` when `|cross(u, v)| < k_limb_straight_sine`.
///   Otherwise `n = unit(cross(u, v))`, `u0 = lateralDirection(rollReference(kind))`, `n_ref =
///   R_{u0->u}(right)`, the shortest-arc rotation taking `u0` onto `u` applied to `right`
///   (Rodrigues: with `c = dot(u0, u)`, `k = cross(u0, u)`, `R x = c x + cross(k, x) + k dot(k,
///   x) / (1 + c)`; unit and orthogonal to `u`), and `psi = atan2(dot(u, cross(n_ref, n)),
///   dot(n_ref, n))` in degrees, an `atan2` of -180 becoming 180, so `psi` lies in `(-180, 180]`.
///   Properties: for every `u` with `theta_u = 90` (the sagittal plane) `n_ref = right` (within
///   rounding), so every bend whose hinge `n` is `+right` has the same `psi` (0) at every
///   `alpha_u`, and every bend with hinge `-right` has `psi = 180`; reversing the bend plane (`v`
///   mirrored through the line of `u`) changes `psi` by 180 (mod 360); a left limb's (mirrored)
///   directions give the same `psi` as the mirror-image right limb's. `phi` does not depend on
///   `kind`. Pure.
[[nodiscard]] LimbBend limbBend(LimbKind kind, LimbDirections const& d);

/// \brief The elbow and wrist (or knee and ankle) of limb `limb` for directions `d`, with the
///   shoulder (hip) at its rest offset on `parent`: with `B = limbBones(limb)`, `j =
///   suitSkeleton(suit).joint`, `S = bonePoint(parent, j[B.first] - j[B.parent])`, `[L_u, L_l] =
///   limbRestLengthsMm(suit, limb)`, `u = lateralDirection(theta_u, alpha_u, ±parent.right,
///   parent.forward, parent.up)` and `v` likewise (`-parent.right` for a left limb): `[0] = S + L_u
///   u`, `[1] = [0] + L_l v`.
/// \pre `suit` valid; `parent` orthonormal.
/// \detail Inverse of `jointAngles`' limb part: for a pose whose shoulder (hip) sits at its rest
///   offset on the parent bone and whose segments have the rest lengths (every `torsoSkeletonPose`
///   pose, and every `posedSkeleton` arm in its `k_ready` hold), `limbJointsFrom(suit, limb,
///   parent, jointAngles(suit, pose).limbs[limb])` returns the pose's joints within 1e-6 mm. An
///   arm that `humanArmPoses` solves has the segment lengths `upper_arm_length` and
///   `forearm_length` of the body proportions, which differ from the rest lengths by about a
///   millimetre; there only the directions are reproduced. Pure.
[[nodiscard]] std::array<Vec3<Length>, 2> limbJointsFrom(suit::SuitType suit, Limb limb,
                                                         BoneFrame const& parent,
                                                         LimbDirections const& d);

}  // namespace unbound
