#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/weapon/slot.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"

// The switch path of a pair-carried gun (PLAN-weapon-stow-and-equip): its stow across the back and
// the keyframes of its swing around the hips into the hands and back, and the box blend every
// switch path is built from. Shared by the drawn weapon boxes (:weapon), the human arms
// (:human_arm) and the carrier pairs (:carrier_arm). Presentation only; pure, header-only.
namespace unbound {

/// \brief `from` at `t == 0`, `to` at `t == 1`, in between a lerp of `center` and of the
///   `forward`/`right` axes re-orthonormalised (`forward` normalised, `right` made orthogonal to
///   it and normalised, `up = cross(right, forward)`); `half_extents` are `to`'s. `t` is clamped
///   to [0, 1]. If a lerped axis is shorter than 1e-6 (anti-parallel ends) the basis is `to`'s.
///   The result's axes are always unit length and mutually orthogonal.
[[nodiscard]] inline WeaponBoxPose blendWeaponPose(WeaponBoxPose const& from,
                                                   WeaponBoxPose const& to, double t) {
    double const clamped_t = std::clamp(t, 0.0, 1.0);
    Vec3<Length> const center = from.center + (to.center - from.center) * clamped_t;
    Vec3<double> const forward_lerp = from.forward * (1.0 - clamped_t) + to.forward * clamped_t;
    Vec3<double> const right_lerp = from.right * (1.0 - clamped_t) + to.right * clamped_t;

    Vec3<double> forward = to.forward;
    Vec3<double> right = to.right;
    Vec3<double> up = to.up;
    double const forward_len = magnitude(forward_lerp);
    if (forward_len >= 1e-6) {
        Vec3<double> const forward_unit = forward_lerp * (1.0 / forward_len);
        Vec3<double> const right_ortho = right_lerp - forward_unit * dot(right_lerp, forward_unit);
        double const right_len = magnitude(right_ortho);
        if (right_len >= 1e-6) {
            forward = forward_unit;
            right = right_ortho * (1.0 / right_len);
            up = cross(right, forward);
        }
    }
    return WeaponBoxPose{center, forward, right, up, to.half_extents};
}

/// \brief The named boxes of a pair-carried gun's switch path (PLAN-weapon-stow-and-equip,
///   PLAN-utility-arm-layout D4): `k_stow` lying flat across the back, `k_hand_over` muzzle down
///   beside the right hip where the right hand takes it, `k_front_turned` turned to point across
///   to the left, `k_hand_back` pointing back beside the left flank where the carrier takes it
///   back, `k_hip_up` pointing up beside the left hip (the left-flank return). The medium
///   carrier's keys equal the small carrier's except `k_stow` (D8).
enum class SwingKey : std::uint8_t { k_stow, k_hand_over, k_front_turned, k_hand_back, k_hip_up };

namespace detail {

/// \brief `swingKeyframe` for `weapon` (its box `weaponFrameVec(weaponFoldedHalfExtents(weapon))`,
///   its grip `weaponGripHalfExtents(weapon)`) on the carrier `carrier` (the medium stow for
///   `k_medium`, the small stow for every other class; every other key is the same for both),
///   placed on `torso` (a `torsoSkeletonPose` of `state`): `k_hand_over` and `k_hip_up` on its
///   pelvis bone, every other key on its chest bone.
/// \pre `torso` a pose of `state`'s suit.
[[nodiscard]] inline WeaponBoxPose swingKeyframeFor(PlayerState const& state,
                                                    SkeletonPose const& torso,
                                                    weapon::WeaponType weapon,
                                                    weapon::WeaponCategoryType carrier,
                                                    SwingKey key) {
    Bone const bone =
        key == SwingKey::k_hand_over || key == SwingKey::k_hip_up ? Bone::k_pelvis : Bone::k_chest;
    BoneFrame const& frame = torso.bones[toUnderlying(bone)];
    SuitGeometry const& geometry = suitGeometry(state.suit_type);
    BodyLandmarks const land = bodyLandmarks(geometry.body_proportions);
    Vec3<Length> const half_extents = weaponFrameVec(weaponFoldedHalfExtents(weapon));
    double const x = half_extents.x.numerical_value_in(mm);
    double const y = half_extents.y.numerical_value_in(mm);
    double const z = half_extents.z.numerical_value_in(mm);
    Vec3<double> const r{1.0, 0.0, 0.0};
    Vec3<double> const f{0.0, 1.0, 0.0};
    Vec3<double> const u{0.0, 0.0, 1.0};
    Vec3<double> forward{};
    Vec3<double> up{};
    Vec3<double> right{};
    FrameOffsetMm anchor{};
    Vec3<double> offset{};
    switch (key) {
        case SwingKey::k_stow: {
            anchor = {.right = 0 * mm, .forward = land.backpack_rear - k_stow_gap, .up = {}};
            if (carrier == weapon::WeaponCategoryType::k_medium) {
                forward = r;
                up = f * -1.0;
                right = u * -1.0;
                anchor.up = land.backpack_top - k_medium_stow_drop;
                offset = f * -y - u * x;
            } else {
                forward = r * -1.0;
                up = f;
                right = u * -1.0;
                anchor.up = geometry.stow_floor_up + geometry.carriers.small_pair.segment_radius +
                            k_stow_gap;
                offset = f * -y + u * x;
            }
            break;
        }
        case SwingKey::k_hand_over: {
            FrameOffsetMm const grip = weaponGripHalfExtents(weapon);
            auto const trigger_back =
                static_cast<double>((grip.forward * 2 / 3).numerical_value_in(mm));
            auto const trigger_below = static_cast<double>(
                (grip.up + k_weapon_trigger_half_extents.up).numerical_value_in(mm));
            forward = u * -1.0;
            up = f;
            right = r;
            anchor = geometry.handover;
            offset = r * x - u * trigger_back + f * trigger_below;
            break;
        }
        case SwingKey::k_front_turned:
            forward = r * -1.0;
            up = u;
            right = f;
            anchor = mirroredAcrossRight(derivedHandBack(geometry.body_proportions));
            offset = r * -z;
            break;
        case SwingKey::k_hand_back:
            forward = f * -1.0;
            up = u;
            right = r * -1.0;
            anchor = mirroredAcrossRight(derivedHandBack(geometry.body_proportions));
            offset = r * -x;
            break;
        case SwingKey::k_hip_up:
            forward = u;
            up = r * -1.0;
            right = f * -1.0;
            anchor = mirroredAcrossRight(geometry.swing);
            offset = r * -y;
            break;
    }
    auto const world = [&](Vec3<double> const& d) { return boneDirection(frame, d); };
    Vec3<Length> const center =
        restPointOn(state.suit_type, torso, bone, anchor) + world(offset) * (1.0 * mm);
    return WeaponBoxPose{center, world(forward), world(right), world(up), half_extents};
}

}  // namespace detail

/// \brief Whether the current slot's carrier needs the human hand on `side` (`k_left` or
///   `k_right`) before half its switch, i.e. gives that hand a target other than its ready wrist
///   for some `t < 1/2` (animation/human_arm_pose.hpp `humanArmPoses`): the right hand for a
///   `k_small` or `k_medium` carrier (it reaches for the hand-over key beside the right hip,
///   PLAN-utility-arm-layout D8) or a `k_side_arm` carrier (it draws the side arm); the left hand
///   for a `k_large` or `k_arm` carrier (the laser arm); neither for `k_melee`, `k_none` or
///   `k_count`. A melee swing in flight is not counted. Pure.
/// \pre `state.slots.current < k_inventory_slot_count`; `side` is `k_left` or `k_right`.
[[nodiscard]] inline bool currentSlotNeedsHand(PlayerState const& state, BodySide side) {
    using Category = weapon::WeaponCategoryType;
    Category const incoming = carrierClass(state.suit_type, state.loadout.weapons,
                                           static_cast<InventorySlot>(state.slots.current));
    if (side == BodySide::k_right) {
        return incoming == Category::k_small || incoming == Category::k_medium ||
               incoming == Category::k_side_arm;
    }
    return incoming == Category::k_large || incoming == Category::k_arm;
}

/// \brief Whether the just-left slot `slot` returns beside its own flank: true exactly when `slot`
///   is `state.slots.previous`, differs from `state.slots.current`, is pair-carried
///   (`carrierClass` `k_small` or `k_medium`), and the current slot needs the left hand
///   (`currentSlotNeedsHand(state, k_left)`: a `k_large` or `k_arm` carrier), whose flank the
///   unequip path otherwise hands the gun back on. Then the gun runs its own equip path backwards
///   (`unequipSwingPose`) through the hand-over key beside the right hip, held by the right hand,
///   which the current slot never needs as well. The same rule for both pair classes
///   (PLAN-utility-arm-layout D8). Independent of the switch progress. Pure.
/// \pre `slot`, `state.slots.current`, `state.slots.previous` < `k_inventory_slot_count`.
[[nodiscard]] inline bool returnsBesideOwnFlank(PlayerState const& state, InventorySlot slot) {
    using Category = weapon::WeaponCategoryType;
    auto const index = static_cast<std::size_t>(slot);
    if (state.slots.previous == state.slots.current || index != state.slots.previous) return false;
    Category const outgoing = carrierClass(state.suit_type, state.loadout.weapons, slot);
    if (outgoing != Category::k_small && outgoing != Category::k_medium) return false;
    return currentSlotNeedsHand(state, BodySide::k_left);
}

/// \brief The box of `slot`'s gun at `key`, for its carrier `c = carrierClass(state.suit_type,
///   state.loadout.weapons, slot)` (`k_small` or `k_medium`). Half extents `(x, y, z) =
///   weaponFrameVec(weaponFoldedHalfExtents(weapon))` (also the result's). With `T =
///   torsoSkeletonPose(state, aim.frame, motion)` and `b` the key's bone (`k_pelvis` for
///   `k_hand_over` and `k_hip_up`, `k_chest` for every other key): `R`, `F`, `U` the `right`,
///   `forward`, `up` of `T.bones[b]`, `P(o) = restPointOn(suit, T, b, o)`; with the zero motion
///   that is `R = h.right`, `F = h.horizontal`, `U = (0, 0, 1)` exactly and `P(o)` the point
///   `detail::bodyPoint` places at `h` for `o`, within 1e-6 mm (`h =
///   detail::headingBasis(aim.frame)`). With `L = bodyLandmarks(suit)`, `G = suitGeometry(suit)`,
///   `A = G.handover`, `g = weaponGripHalfExtents(weapon)` (`g.forward` its half length, `g.up`
///   its half height) and a box written `{forward, up, right; center}`, the keys are:
///   - `k_stow`, small carrier: `{-R, F, -U; P(0, L.backpack_rear - k_stow_gap, G.stow_floor_up
///     + s) - F*y + U*x}` with `s = G.carriers.small_pair.segment_radius + k_stow_gap`: lying
///     across the lower pack pointing left, rolled so its top face lies on the plane `k_stow_gap`
///     behind the pack's rear face and its grip and trigger box face back, away from the pack; its
///     lower side (the `right` extent is vertical) `s` above the stow floor (`G.stow_floor_up`,
///     the top of the highest main orb or the pack's bottom, capped 1 mm below the pack's top,
///     PLAN-compact-pods C6), so the small pair's first segment, rooted on the stow floor at the
///     pack's side edge, runs under it and every main orb whose top lies below the cap lies below
///     it. Raising the floor by `d` translates the box by `U*d`.
///   - `k_stow`, medium carrier: `{R, -F, -U; P(0, L.backpack_rear - k_stow_gap, L.backpack_top -
///     k_medium_stow_drop) - F*y - U*x}`: lying across the upper pack pointing right, its bottom
///     face (grip and trigger box toward the pack, the trigger inside the pack's wider upper part)
///     on the plane `k_stow_gap` behind the pack, its top side `k_medium_stow_drop` below the
///     pack's top; not the small stow's mirror image, because only the small stow is rolled
///     grip-back (`ArmGeometry` explains why).
///   - `k_hand_over` (PLAN-utility-arm-layout D4): `{-U, F, R; P(A) + R*x - U*(2 g.forward / 3) +
///     F*(g.up + k_weapon_trigger_half_extents.up)}` (`2 g.forward / 3` in integer mm, truncating,
///     as `weaponTriggerBox`): muzzle down beside the right hip, its top face forward so the grip
///     and the trigger box face back, its right face outward; its inner (`-right`) face lies on
///     the plane `right = A.right` (`derivedSwing`'s, outside the drawn hip ball) and the centre of
///     its trigger box (`weaponTriggerBox(weapon, c)`) lies at `forward = A.forward`
///     (`k_handover_lead` ahead of the hip joints), `up = A.up` (their height). Rest clearance
///     (PLAN-utility-arm-layout A10): at rest (zero motion, level aim) no point of any part of
///     `weaponPartPoses(K(k_hand_over), w, 0, 1, 0, c)` (folded, its trigger box included) lies
///     inside a part of `bodyPartPoses(state, aim.frame)` other than the human arm kinds
///     (`k_upper_arm`, `k_elbow_joint`, `k_forearm`, `k_hand`), for every gun `w` of the stow set
///     (`armLayoutStows` of animation/arm_layout.hpp: side arm and small on the small carrier,
///     side arm, small and medium on the medium carrier, the ball launcher excepted) on every
///     suit; measured 2026-10-06 on a 9 x 9 x 9 grid per part, the nearest part is the drawn right
///     hip ball, 24.4, 34.3 and 44.3 mm clear on the light, medium and heavy (the pistol).
///   - `k_front_turned`: `{-R, U, F; P(K) - R*z}` with `K = mirroredAcrossRight(derivedHandBack(
///     G.body_proportions))` (the former hand-over anchor beside the left flank, kept until step
///     5): turned to point left, its rear face at `K`.
///   - `k_hand_back`: `{-F, U, -R; P(K) - R*x}`: pointing back beside the left flank, its inner
///   face
///     on the plane through `K`.
///   - `k_hip_up`: `{U, -R, -F; P(mirroredAcrossRight(G.swing)) - R*y}`: pointing up beside the
///   left
///     hip, top face outward, its bottom face on the mirrored swing plane.
///   Every key but `k_stow` is the same construction for both carriers (PLAN-utility-arm-layout
///   D8: medium guns follow the small-carrier switch rules). Both stows lie on the mirror plane
///   (centre `right == 0`). When the two stowed guns are together taller than the pack less
///   `k_medium_stow_drop` and `s` (`2 x_small + 2 x_medium > (L.backpack_top - G.stow_floor_up)
///   - k_medium_stow_drop - s`) they overlap by the excess: accepted here (on the
///   PLAN-thruster-orbs slim pack up to 199 mm for a disc launcher S under a disc launcher M on the
///   medium, 183 mm on the heavy; the ball launcher, a 310 mm cube, overlaps any medium stow); the
///   thruster layout keeps the stows of `armLayoutStows` apart (PLAN-compact-pods C6). Axes unit,
///   orthogonal, `up == cross(right, forward)`. Depends on `aim.frame` through its heading only.
///   Pure.
/// \pre `aim.frame` unit; `slot` is `k_weapon_1..4`, occupied, and carried by `k_small` or
///   `k_medium`; every field of `motion` finite.
/// \detail `motion`: the body's motion; body-attached points and directions follow
///   `torsoSkeletonPose(state, aim.frame, motion)` (chest, or pelvis for the hip keys),
///   world-referenced ones do not. With the zero motion the result is what the function returned
///   before this parameter existed; every reach and clearance statement above is for the zero
///   motion. Every key is body-attached: with `C` the rigid map that takes the rest chest frame
///   onto the posed one (`C(x) = T.chest.origin + boneDirection(T.chest, the rest chest's axes
///   applied inversely to x - R.chest.origin)`, `R = restSkeletonPose(state, aim.frame)`) and `V`
///   likewise for the pelvis, `k_stow`, `k_front_turned` and `k_hand_back` are `C` of their
///   zero-motion boxes (centre and axes) and `k_hand_over` and `k_hip_up` are `V` of theirs.
[[nodiscard]] inline WeaponBoxPose swingKeyframe(PlayerState const& state, WeaponAim const& aim,
                                                 InventorySlot slot, SwingKey key,
                                                 BodyMotion const& motion = {}) {
    weapon::WeaponType const weapon = state.loadout.weapons[static_cast<std::size_t>(slot)];
    return detail::swingKeyframeFor(state, torsoSkeletonPose(state, aim.frame, motion), weapon,
                                    carrierClass(state.suit_type, state.loadout.weapons, slot),
                                    key);
}

/// \brief The box of the just-left pair-carried slot `slot` at stow progress `t` (its unequip;
///   callers pass `slotStowProgress`), the same rule for the small and the medium carrier
///   (PLAN-utility-arm-layout D8), with `K(key) = swingKeyframe(state, aim, slot, key, motion)`,
///   `G' = firingWeaponPose(state, aim, slot)` (world-referenced, unchanged by `motion`) and
///   `blend = blendWeaponPose`: when `returnsBesideOwnFlank(state, slot)`, its equip path
///   backwards through the hand-over key beside the right hip: `blend(G', K(k_hand_over), 2t)`
///   for `t <= 1/2`, `blend(K(k_hand_over), K(k_stow), 2t - 1)` after; otherwise the left-flank
///   unequip path: `blend(G', K(k_front_turned), 4t)` for `t <= 1/4`, `blend(K(k_front_turned),
///   K(k_hand_back), 4t - 1)` for `1/4 < t <= 1/2`, `blend(K(k_hand_back), K(k_hip_up), 4t - 2)`
///   for `1/2 < t <= 3/4`, `blend(K(k_hip_up), K(k_stow), 4t - 3)` after. Side-arm draw
///   (PLAN-weapon-readiness round 1: no hand holds the gun, its pair carries it close to the body
///   from the first frame): when `carrierClass` of `state.slots.current` is `k_side_arm`, with `a
///   = slotSwitchDuration(suit, weapons, current) / suit::describe(suit).slot_switch_duration`
///   (the side-arm draw's share of the stow), the equip path backwards compressed so the gun
///   reaches the hand-over key while the side arm is drawn: `blend(G', K(k_hand_over), t / a)`
///   for `t <= a`, `blend(K(k_hand_over), K(k_stow), (t - a) / (1 - a))` after; this rule wins
///   over the two above. `t` is not clamped by this function (the blends clamp). Pure.
/// \pre `aim.frame` unit; `slot` is `k_weapon_1..4`, occupied and carried by `k_small` or
///   `k_medium`; `state.slots.current`, `state.slots.previous` < `k_inventory_slot_count`; every
///   field of `motion` finite.
/// \detail `motion`: the body's motion; body-attached points and directions follow
///   `torsoSkeletonPose(state, aim.frame, motion)` (chest, or pelvis for the hip keys),
///   world-referenced ones do not. With the zero motion the result is what the function returned
///   before this parameter existed; every reach and clearance statement above is for the zero
///   motion. Each end of every blend is computed in its own frame and the blend is unchanged.
[[nodiscard]] inline WeaponBoxPose unequipSwingPose(PlayerState const& state, WeaponAim const& aim,
                                                    InventorySlot slot, double t,
                                                    BodyMotion const& motion = {}) {
    WeaponBoxPose const held_as_if_current = firingWeaponPose(state, aim, slot);
    WeaponBoxPose const stow = swingKeyframe(state, aim, slot, SwingKey::k_stow, motion);
    auto const current = static_cast<InventorySlot>(state.slots.current);
    if (carrierClass(state.suit_type, state.loadout.weapons, current) ==
        weapon::WeaponCategoryType::k_side_arm) {
        WeaponBoxPose const hand_over =
            swingKeyframe(state, aim, slot, SwingKey::k_hand_over, motion);
        double const a =
            static_cast<double>(
                toNanos(slotSwitchDuration(state.suit_type, state.loadout.weapons, current))) /
            static_cast<double>(toNanos(suit::describe(state.suit_type).slot_switch_duration));
        if (t <= a) return blendWeaponPose(held_as_if_current, hand_over, t / a);
        return blendWeaponPose(hand_over, stow, (t - a) / (1.0 - a));
    }
    if (returnsBesideOwnFlank(state, slot)) {
        WeaponBoxPose const hand_over =
            swingKeyframe(state, aim, slot, SwingKey::k_hand_over, motion);
        if (t <= 0.5) return blendWeaponPose(held_as_if_current, hand_over, 2.0 * t);
        return blendWeaponPose(hand_over, stow, 2.0 * t - 1.0);
    }
    WeaponBoxPose const turned = swingKeyframe(state, aim, slot, SwingKey::k_front_turned, motion);
    WeaponBoxPose const hand_back = swingKeyframe(state, aim, slot, SwingKey::k_hand_back, motion);
    WeaponBoxPose const hip_up = swingKeyframe(state, aim, slot, SwingKey::k_hip_up, motion);
    if (t <= 0.25) return blendWeaponPose(held_as_if_current, turned, 4.0 * t);
    if (t <= 0.5) return blendWeaponPose(turned, hand_back, 4.0 * t - 1.0);
    if (t <= 0.75) return blendWeaponPose(hand_back, hip_up, 4.0 * t - 2.0);
    return blendWeaponPose(hip_up, stow, 4.0 * t - 3.0);
}

}  // namespace unbound
