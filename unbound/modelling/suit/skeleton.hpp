#pragma once

#include <array>
#include <cstddef>
#include <optional>

#include "unbound/common/enum.hpp"
#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body_proportions.hpp"

// A suit's skeleton: the bones, their parent tree, and the rest joints built from the body
// proportions (PLAN-mannequin-skeleton), as integer mm in the body frame. The body parts that hang
// on the bones are in body.hpp; the per-suit table is in suit_geometry.hpp; the posed frames are
// animation/skeleton_pose.hpp.
namespace unbound {
inline namespace modelling {

/// \brief The bones of a suit's skeleton. The order is the pose order: a bone's parent always has
///   a smaller value. Left bones come before their right twins.
enum class Bone : U8 {
    k_pelvis,
    k_abdomen,
    k_chest,
    k_neck,
    k_head,
    k_left_upper_arm,
    k_left_forearm,
    k_left_hand,
    k_right_upper_arm,
    k_right_forearm,
    k_right_hand,
    k_left_thigh,
    k_left_shin,
    k_left_foot,
    k_right_thigh,
    k_right_shin,
    k_right_foot,
    k_count  ///< sentinel (must stay last)
};

/// \brief Number of bones (`Bone::k_count` as a size).
inline constexpr std::size_t k_bone_count = 17;

static_assert(k_bone_count == toUnderlying(Bone::k_count), "k_bone_count must match Bone");

/// \brief The parent of `bone`: `nullopt` for `k_pelvis`; `k_pelvis` for `k_abdomen` and both
///   thighs; `k_abdomen` for `k_chest`; `k_chest` for `k_neck` and both upper arms; `k_neck` for
///   `k_head`; the upper arm for a forearm, the forearm for a hand, the thigh for a shin, the shin
///   for a foot (same side). A parent's value is always smaller than its child's.
/// \pre `bone != Bone::k_count`.
[[nodiscard]] constexpr std::optional<Bone> boneParent(Bone bone) {
    switch (bone) {
        case Bone::k_abdomen:
        case Bone::k_left_thigh:
        case Bone::k_right_thigh:
            return Bone::k_pelvis;
        case Bone::k_chest:
            return Bone::k_abdomen;
        case Bone::k_neck:
        case Bone::k_left_upper_arm:
        case Bone::k_right_upper_arm:
            return Bone::k_chest;
        case Bone::k_head:
            return Bone::k_neck;
        case Bone::k_left_forearm:
            return Bone::k_left_upper_arm;
        case Bone::k_left_hand:
            return Bone::k_left_forearm;
        case Bone::k_right_forearm:
            return Bone::k_right_upper_arm;
        case Bone::k_right_hand:
            return Bone::k_right_forearm;
        case Bone::k_left_shin:
            return Bone::k_left_thigh;
        case Bone::k_left_foot:
            return Bone::k_left_shin;
        case Bone::k_right_shin:
            return Bone::k_right_thigh;
        case Bone::k_right_foot:
            return Bone::k_right_shin;
        case Bone::k_pelvis:
        case Bone::k_count:
            break;
    }
    return std::nullopt;
}

/// \brief `bone`'s twin on the other side: left and right swapped for arm and leg bones, `bone`
///   itself for `k_pelvis`, `k_abdomen`, `k_chest`, `k_neck`, `k_head`. Its own inverse.
/// \pre `bone != Bone::k_count`.
[[nodiscard]] constexpr Bone mirroredBone(Bone bone) {
    switch (bone) {
        case Bone::k_left_upper_arm:
            return Bone::k_right_upper_arm;
        case Bone::k_left_forearm:
            return Bone::k_right_forearm;
        case Bone::k_left_hand:
            return Bone::k_right_hand;
        case Bone::k_right_upper_arm:
            return Bone::k_left_upper_arm;
        case Bone::k_right_forearm:
            return Bone::k_left_forearm;
        case Bone::k_right_hand:
            return Bone::k_left_hand;
        case Bone::k_left_thigh:
            return Bone::k_right_thigh;
        case Bone::k_left_shin:
            return Bone::k_right_shin;
        case Bone::k_left_foot:
            return Bone::k_right_foot;
        case Bone::k_right_thigh:
            return Bone::k_left_thigh;
        case Bone::k_right_shin:
            return Bone::k_left_shin;
        case Bone::k_right_foot:
            return Bone::k_left_foot;
        case Bone::k_pelvis:
        case Bone::k_abdomen:
        case Bone::k_chest:
        case Bone::k_neck:
        case Bone::k_head:
        case Bone::k_count:
            break;
    }
    return bone;
}

/// \brief The sine of the rest upper arm's abduction (out from the body about the forward axis),
///   per mille: about 4 degrees (developer decision 2026-10-05, PLAN-joint-limits: the rest elbow
///   and forearm clear the abdomen and pelvis by the joint-limit table's depth-2 bound).
inline constexpr I32 k_rest_arm_abduction_sin_per_mille = 70;

/// \brief The cosine of the rest upper arm's abduction, per mille, derived from the sine (the one
///   angle source): `sqrt(1000² - k_rest_arm_abduction_sin_per_mille²)` rounded to the nearest
///   integer, 998 (so the abducted upper arm keeps its length within the integer rounding).
inline constexpr I32 k_rest_arm_abduction_cos_per_mille = [] {
    I32 const square =
        (1000 * 1000) - (k_rest_arm_abduction_sin_per_mille * k_rest_arm_abduction_sin_per_mille);
    I32 root = 0;
    while ((root + 1) * (root + 1) <= square) ++root;
    return ((root + 1) * (root + 1)) - square < square - (root * root) ? root + 1 : root;
}();

/// \brief A suit's rest skeleton: `joint[b]` is the pivot of bone `b` in the body frame (origin at
///   the feet, `right`/`forward` along the horizontal heading, `up` world up), integer mm. Every
///   bone's rest axes are the body frame's.
struct Skeleton {
    std::array<FrameOffsetMm, k_bone_count> joint;
    constexpr bool operator==(Skeleton const&) const = default;
};

/// \brief The rest skeleton of `p`. Pure, constexpr, integer arithmetic (`/` truncates toward
///   zero).
/// \detail With `shw = shoulder_half_width`, `hhw = hip_half_width`, as `(right, forward, up)`:
///   - `k_pelvis` `(0, 0, hip_up)`; `k_abdomen` `(0, 0, abdomen_joint_up)`; `k_chest` `(0, 0,
///     chest_joint_up)`; `k_neck` `(0, 0, neck_up)`; `k_head` `(0, 0, head_joint_up)`.
///   - right upper arm (the shoulder): `(shw, 0, shoulder_up)`; right forearm (the elbow): `(shw +
///     upper_arm_length * 49 * s / 50000, upper_arm_length / 5, shoulder_up - upper_arm_length * 49
///     * c / 50000)` with `s = k_rest_arm_abduction_sin_per_mille`, `c =
///     k_rest_arm_abduction_cos_per_mille` (the hanging part of the upper arm abducted by about 4
///     degrees about the forward axis); right hand (the wrist): `(elbow.right - forearm_length /
///     10, elbow.forward + forearm_length, elbow.up)` (the ready pose; the forearm rides the
///     elbow).
///   - right thigh (the hip): `(hhw, 0, hip_up)`; right shin (the knee): `(hhw, 20, knee_up)`;
///     right foot (the ankle): `(hhw, 0, ankle_up)`.
///   - every left joint is `mirroredAcrossRight` of `joint[mirroredBone(b)]`.
///   Centre joints have `right == forward == 0`. For proportions whose heights are ordered as the
///   suit table's (`hip_up < abdomen_joint_up < chest_joint_up < neck_up < head_joint_up`), every
///   centre joint lies strictly above its parent's.
[[nodiscard]] constexpr Skeleton buildSkeleton(BodyProportions const& p) {
    Skeleton skeleton{};
    std::array<FrameOffsetMm, k_bone_count>& joint = skeleton.joint;
    auto const centre = [](MilliMeterI32 up) {
        return FrameOffsetMm{.right = 0 * mm, .forward = 0 * mm, .up = up};
    };
    joint[toUnderlying(Bone::k_pelvis)] = centre(p.hip_up);
    joint[toUnderlying(Bone::k_abdomen)] = centre(p.abdomen_joint_up);
    joint[toUnderlying(Bone::k_chest)] = centre(p.chest_joint_up);
    joint[toUnderlying(Bone::k_neck)] = centre(p.neck_up);
    joint[toUnderlying(Bone::k_head)] = centre(p.head_joint_up);
    FrameOffsetMm const elbow{
        .right = p.shoulder_half_width +
                 p.upper_arm_length * 49 * k_rest_arm_abduction_sin_per_mille / 50000,
        .forward = p.upper_arm_length / 5,
        .up = p.shoulder_up - p.upper_arm_length * 49 * k_rest_arm_abduction_cos_per_mille / 50000};
    joint[toUnderlying(Bone::k_right_upper_arm)] = {
        .right = p.shoulder_half_width, .forward = 0 * mm, .up = p.shoulder_up};
    joint[toUnderlying(Bone::k_right_forearm)] = elbow;
    joint[toUnderlying(Bone::k_right_hand)] = {.right = elbow.right - p.forearm_length / 10,
                                               .forward = elbow.forward + p.forearm_length,
                                               .up = elbow.up};
    joint[toUnderlying(Bone::k_right_thigh)] = {
        .right = p.hip_half_width, .forward = 0 * mm, .up = p.hip_up};
    joint[toUnderlying(Bone::k_right_shin)] = {
        .right = p.hip_half_width, .forward = 20 * mm, .up = p.knee_up};
    joint[toUnderlying(Bone::k_right_foot)] = {
        .right = p.hip_half_width, .forward = 0 * mm, .up = p.ankle_up};
    for (Bone const right_bone :
         {Bone::k_right_upper_arm, Bone::k_right_forearm, Bone::k_right_hand, Bone::k_right_thigh,
          Bone::k_right_shin, Bone::k_right_foot}) {
        joint[toUnderlying(mirroredBone(right_bone))] =
            mirroredAcrossRight(joint[toUnderlying(right_bone)]);
    }
    return skeleton;
}

}  // namespace modelling
}  // namespace unbound
