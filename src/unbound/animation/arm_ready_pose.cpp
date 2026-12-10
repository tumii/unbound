/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/animation/arm_ready_pose.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>

#include "src/unbound/animation/arm_chain.hpp"
#include "src/unbound/animation/arm_rig.hpp"
#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/rail_arm.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/slot.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"
#include "unbound/modelling/weapon/weapon_part.hpp"
#include "unbound/state/agent.hpp"

namespace unbound {
namespace {

using P = Vec3<double>;

/// \brief `v` in untyped mm.
P mmOf(Vec3<Length> const& v) {
    return P{v.x.numerical_value_in(mm), v.y.numerical_value_in(mm), v.z.numerical_value_in(mm)};
}

/// \brief `v` turned by `angle` radians about the unit `axis` (right-hand rule, Rodrigues).
P turnedAbout(P const& v, P const& axis, double angle) {
    double const c = std::cos(angle);
    double const s = std::sin(angle);
    return v * c + cross(axis, v) * s + axis * (dot(axis, v) * (1.0 - c));
}

/// \brief A unit quaternion: `w` the scalar part, `v` the vector part.
struct Quaternion {
    double w;
    P v;
};

/// \brief The rotation taking the orthonormal right-handed axes `(from_r, from_f, from_u)` onto
///   `(to_r, to_f, to_u)` as a unit quaternion with `w >= 0` (Shepperd's method on the matrix
///   `sum_i to_i from_i^T`).
Quaternion rotationBetween(std::array<P, 3> const& from, std::array<P, 3> const& to) {
    std::array<std::array<double, 3>, 3> m{};
    for (std::size_t i = 0; i < 3; ++i) {
        std::array<double, 3> const a{to[i].x, to[i].y, to[i].z};
        std::array<double, 3> const b{from[i].x, from[i].y, from[i].z};
        for (std::size_t r = 0; r < 3; ++r) {
            for (std::size_t c = 0; c < 3; ++c) m[r][c] += a[r] * b[c];
        }
    }
    double const trace = m[0][0] + m[1][1] + m[2][2];
    Quaternion q{};
    if (trace > 0.0) {
        double const k = std::sqrt(trace + 1.0) * 2.0;
        q = {0.25 * k,
             P{(m[2][1] - m[1][2]) / k, (m[0][2] - m[2][0]) / k, (m[1][0] - m[0][1]) / k}};
    } else if (m[0][0] > m[1][1] && m[0][0] > m[2][2]) {
        double const k = std::sqrt(1.0 + m[0][0] - m[1][1] - m[2][2]) * 2.0;
        q = {(m[2][1] - m[1][2]) / k,
             P{0.25 * k, (m[0][1] + m[1][0]) / k, (m[0][2] + m[2][0]) / k}};
    } else if (m[1][1] > m[2][2]) {
        double const k = std::sqrt(1.0 + m[1][1] - m[0][0] - m[2][2]) * 2.0;
        q = {(m[0][2] - m[2][0]) / k,
             P{(m[0][1] + m[1][0]) / k, 0.25 * k, (m[1][2] + m[2][1]) / k}};
    } else {
        double const k = std::sqrt(1.0 + m[2][2] - m[0][0] - m[1][1]) * 2.0;
        q = {(m[1][0] - m[0][1]) / k,
             P{(m[0][2] + m[2][0]) / k, (m[1][2] + m[2][1]) / k, 0.25 * k}};
    }
    double const norm = std::sqrt((q.w * q.w) + dot(q.v, q.v));
    q.w /= norm;
    q.v = q.v * (1.0 / norm);
    if (q.w < 0.0) {
        q.w = -q.w;
        q.v = q.v * -1.0;
    }
    return q;
}

/// \brief The gun axes of the ready path at eased progress `s`: the pitch about
///   `-chest.right` eased, then the eased remainder onto `held`'s axes, re-orthonormalised.
std::array<P, 3> readyAxes(BoneFrame const& chest, WeaponBoxPose const& hang_box,
                           WeaponBoxPose const& held, double s) {
    P const pitch_axis = chest.right * -1.0;
    double const raw = std::atan2(dot(held.forward, chest.forward), dot(held.forward, chest.up));
    double const theta = raw <= -std::numbers::pi / 2.0 ? raw + (2.0 * std::numbers::pi) : raw;
    std::array<P, 3> const hang{hang_box.right, hang_box.forward, hang_box.up};
    std::array<P, 3> pitched{};
    for (std::size_t i = 0; i < 3; ++i) pitched[i] = turnedAbout(hang[i], pitch_axis, theta);
    Quaternion const remainder = rotationBetween(pitched, {held.right, held.forward, held.up});
    double const sine = std::sqrt(dot(remainder.v, remainder.v));
    double const angle = 2.0 * std::atan2(sine, remainder.w);
    std::array<P, 3> eased = hang;
    if (angle >= 1e-12) {
        P const local_axis = turnedAbout(remainder.v * (1.0 / sine), pitch_axis, -theta);
        for (P& a : eased) a = turnedAbout(a, local_axis, angle * s);
    }
    for (P& a : eased) a = turnedAbout(a, pitch_axis, theta * s);
    P const forward = normalized(eased[1]);
    P const right = normalized(eased[0] - forward * dot(eased[0], forward));
    return {right, forward, cross(right, forward)};
}

/// \brief The first numbered slot of `state` whose carrier is `k_large`, else `k_weapon_1`.
InventorySlot largeCarrierSlot(PlayerState const& state) {
    for (InventorySlot const slot : {InventorySlot::k_weapon_1, InventorySlot::k_weapon_2,
                                     InventorySlot::k_weapon_3, InventorySlot::k_weapon_4}) {
        if (carrierClass(state.spawn.suit_type, state.spawn.loadout.weapons, slot) ==
            weapon::WeaponCategoryType::k_large) {
            return slot;
        }
    }
    return InventorySlot::k_weapon_1;
}

}  // namespace

ArmReadyPose armReadySolve(BoneFrame const& chest, Vec3<Length> const& root, Length l,
                           std::array<Vec3<Length>, 3> const& hang_joints,
                           WeaponBoxPose const& hang_box, Length hang_slide,
                           WeaponBoxPose const& held, Length drawn_slide, WeaponPart const& rail,
                           Vec3<Length> const& via, Vec3<double> const& via_hint,
                           Vec3<double> const& fire_hint, double tau) {
    Vec3<Length> const start = hang_joints[2];
    P const chord = mmOf(start - root);
    P const bend = mmOf(hang_joints[1] - root);
    P const hang_hint = normalized(bend - chord * (dot(bend, chord) / dot(chord, chord)));
    if (tau <= 0.0) {
        return ArmReadyPose{
            .gun = hang_box, .joint = hang_joints, .slide = hang_slide, .hint = hang_hint};
    }
    if (tau >= 1.0) {
        ChainPosture const chain =
            railArmSolve(root, l, l, fire_hint, held, rail, drawn_slide).chain;
        return ArmReadyPose{.gun = held,
                            .joint = {chain.joint[0], chain.joint[1], chain.joint[2]},
                            .slide = drawn_slide,
                            .hint = fire_hint};
    }
    double const s = armReadyEase(tau);
    Vec3<Length> const end = railClawAnchor(held, rail, drawn_slide);
    Vec3<Length> const effector =
        start * ((1.0 - s) * (1.0 - s)) + via * (2.0 * s * (1.0 - s)) + end * (s * s);
    Length const slide = hang_slide + (drawn_slide - hang_slide) * s;

    std::array<P, 3> const axes = readyAxes(chest, hang_box, held, s);
    WeaponBoxPose gun{effector, axes[1], axes[0], axes[2], held.half_extents};
    gun.center = effector - (railClawAnchor(gun, rail, slide) - effector);

    P const hint = s < 0.5 ? slerpUnit(hang_hint, via_hint, 2.0 * s, chest.right)
                           : slerpUnit(via_hint, fire_hint, (2.0 * s) - 1.0, chest.right);
    TwoBonePosture const arm = solveTwoBone(root, effector, l, l, hint);
    return ArmReadyPose{
        .gun = gun, .joint = {arm.root, arm.joint, arm.effector}, .slide = slide, .hint = hint};
}

namespace detail {

FrameOffsetMm armReadyViaOffset(ArmReadyPath const& ready, double elevation_deg, double side) {
    double const share = std::clamp(elevation_deg, -89.0, 89.0) / 89.0;
    auto const component = [&](MilliMeterI32 level, MilliMeterI32 pitch) {
        double const value_mm = static_cast<double>(level.numerical_value_in(mm)) +
                                (static_cast<double>(pitch.numerical_value_in(mm)) * share);
        return static_cast<I32>(std::round(value_mm)) * mm;
    };
    FrameOffsetMm const offset{
        .right = component(ready.via_level.right, ready.via_pitch.right),
        .forward = component(ready.via_level.forward, ready.via_pitch.forward),
        .up = component(ready.via_level.up, ready.via_pitch.up)};
    return side > 0.0 ? offset : mirroredAcrossRight(offset);
}

}  // namespace detail

Vec3<Length> armReadyVia(PlayerState const& state, WeaponAim const& aim, double side,
                         BodyMotion const& motion) {
    double const elevation_deg =
        std::asin(std::clamp(aim.frame.z, -1.0, 1.0)) * 180.0 / std::numbers::pi;
    return restPointOn(state.spawn.suit_type, torsoSkeletonPose(state, aim.frame, motion),
                       Bone::k_chest,
                       detail::armReadyViaOffset(suitGeometry(state.spawn.suit_type).arm.ready,
                                                 elevation_deg, side));
}

ArmReadyPose armReadyPose(PlayerState const& state, WeaponAim const& aim, double side,
                          weapon::WeaponType type, double tau, BodyMotion const& motion) {
    SkeletonPose const torso = torsoSkeletonPose(state, aim.frame, motion);
    BoneFrame const& chest = torso.bones[toUnderlying(Bone::k_chest)];
    SuitGeometry const& geometry = suitGeometry(state.spawn.suit_type);
    std::array<Length, 2> const lengths = detail::weaponArmSegmentLengths(state.spawn.suit_type);
    Vec3<Length> const root = detail::weaponArmRootOn(state, torso, side);
    std::array<Vec3<Length>, 4> const forward = armForward(
        root, chest, armKeyframeDirections(ArmKeyframe::k_weapon_idle, state.spawn.suit_type, side),
        lengths, 2);
    std::array<Vec3<Length>, 3> const hang_joints{forward[0], forward[1], forward[2]};
    bool const grapple = type == weapon::WeaponType::k_grapple;
    WeaponPart const rail = *weaponRail(
        type, side > 0.0 ? weapon::WeaponCategoryType::k_arm : weapon::WeaponCategoryType::k_large);
    Vec3<Length> const hang_half =
        weaponFrameVec(grapple ? k_grapple_launcher_half_extents : weaponFoldedHalfExtents(type));
    Length const hang_slide = railHangSlide(rail, hang_half, geometry.arm.hang.rear_drop);
    WeaponBoxPose const hang_box =
        hangingWeaponBox(hang_joints[2], chest, hang_half, rail, hang_slide);
    Vec3<double> const hold_frame =
        side > 0.0 ? (grapple ? aim.frame : holdAimFrame(aim, HoldClass::k_arm))
                   : holdAimFrame(aim, HoldClass::k_large);
    Vec3<double> const fire_hint = railArmHoldHint(state, hold_frame, side, root, chest);
    Vec3<double> const via_hint = railArmFireHint(
        chest, side > 0.0 ? geometry.arm.ready.via_hint : geometry.arm.ready.large_via_hint, side);
    if (tau <= 0.0) {
        return armReadySolve(chest, root, lengths[0], hang_joints, hang_box, hang_slide, hang_box,
                             hang_slide, rail, hang_joints[2], via_hint, fire_hint, tau);
    }

    WeaponBoxPose const held =
        grapple ? detail::heldGunBox(
                      heldGunMuzzleAnchor(state, aim.frame, weapon::WeaponType::k_grapple,
                                          HoldClass::k_arm),
                      weapon::WeaponType::k_grapple)
                : firingWeaponPose(state, aim,
                                   side > 0.0 ? InventorySlot::k_arm : largeCarrierSlot(state));
    return armReadySolve(chest, root, lengths[0], hang_joints, hang_box, hang_slide, held,
                         MilliMeterF64{railGripSlide(rail)}, rail,
                         armReadyVia(state, aim, side, motion), via_hint, fire_hint, tau);
}

}  // namespace unbound
