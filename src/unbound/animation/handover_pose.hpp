#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/weapon/slot.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"

// The switch path of a pair-carried gun: its stow across the back and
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

/// \brief The named boxes of a pair-carried gun's switch path: `k_stow` lying flat across the
///   back, `k_hand_over` muzzle down beside the right hip (grip back) where the right hand takes
///   it from the pair, `k_hand_back` its mirror image (muzzle down beside the left hip) where the
///   left hand brings it and the pair's left member takes it back. The medium carrier's keys equal
///   the small carrier's except `k_stow`.
enum class SwingKey : std::uint8_t { k_stow, k_hand_over, k_hand_back };

namespace detail {

/// \brief `swingKeyframe` for `weapon` (its box `weaponFrameVec(weaponFoldedHalfExtents(weapon))`,
///   its grip `weaponGripHalfExtents(weapon)`) on the carrier `carrier` (the medium stow for
///   `k_medium`, the small stow for every other class; every other key is the same for both),
///   placed on `torso` (a `torsoSkeletonPose` of `state`) with the hand-over anchor `handover`
///   (body frame, in place of `suitGeometry(state.spawn.suit_type).handover`; `k_hand_back` uses
///   its mirror image): `k_hand_over` and `k_hand_back` on its pelvis bone, `k_stow` on its chest
///   bone.
/// \pre `torso` a pose of `state`'s suit.
[[nodiscard]] inline WeaponBoxPose swingKeyframeAt(PlayerState const& state,
                                                   SkeletonPose const& torso,
                                                   weapon::WeaponType weapon,
                                                   weapon::WeaponCategoryType carrier, SwingKey key,
                                                   FrameOffsetMm handover) {
    Bone const bone = key == SwingKey::k_stow ? Bone::k_chest : Bone::k_pelvis;
    BoneFrame const& frame = torso.bones[toUnderlying(bone)];
    SuitGeometry const& geometry = suitGeometry(state.spawn.suit_type);
    BodyLandmarks const land = bodyLandmarks(geometry.body_proportions);
    Vec3<Length> const half_extents = weaponFrameVec(weaponFoldedHalfExtents(weapon));
    double const x = half_extents.x.numerical_value_in(mm);
    double const y = half_extents.y.numerical_value_in(mm);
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
            anchor = {.right = 0 * mm, .forward = land.stow_seat - k_stow_gap, .up = {}};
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
        case SwingKey::k_hand_over:
        case SwingKey::k_hand_back: {
            FrameOffsetMm const grip = weaponGripHalfExtents(weapon);
            auto const trigger_back = static_cast<double>(
                (-weaponTriggerBox(weapon, weapon::describe(weapon).category)->offset.forward)
                    .numerical_value_in(mm));
            auto const trigger_below = static_cast<double>(
                (grip.up + k_weapon_trigger_half_extents.up).numerical_value_in(mm));
            double const side = key == SwingKey::k_hand_over ? 1.0 : -1.0;
            forward = u * -1.0;
            up = f;
            right = r;
            anchor = key == SwingKey::k_hand_over ? handover : mirroredAcrossRight(handover);
            offset = r * (side * x) - u * trigger_back + f * trigger_below;
            break;
        }
    }
    auto const world = [&](Vec3<double> const& d) { return boneDirection(frame, d); };
    Vec3<Length> const center =
        restPointOn(state.spawn.suit_type, torso, bone, anchor) + world(offset) * (1.0 * mm);
    return WeaponBoxPose{center, world(forward), world(right), world(up), half_extents};
}

/// \brief `swingKeyframeAt(state, torso, weapon, carrier, key,
///   suitGeometry(state.spawn.suit_type).handover)`: the key with the suit's own hand-over anchor.
/// \pre `torso` a pose of `state`'s suit.
[[nodiscard]] inline WeaponBoxPose swingKeyframeFor(PlayerState const& state,
                                                    SkeletonPose const& torso,
                                                    weapon::WeaponType weapon,
                                                    weapon::WeaponCategoryType carrier,
                                                    SwingKey key) {
    return swingKeyframeAt(state, torso, weapon, carrier, key,
                           suitGeometry(state.spawn.suit_type).handover);
}

}  // namespace detail

/// \brief Whether the current slot's carrier needs the human hand on `side` (`k_left` or
///   `k_right`) before half its switch, i.e. gives that hand a target other than its ready wrist
///   for some `t < 1/2` (animation/human_arm_pose.hpp `humanArmPoses`): the right hand for a
///   `k_small` or `k_medium` carrier (it reaches for the hand-over key beside the right hip)
///   or a `k_side_arm` carrier (it draws the side arm); the left hand
///   for a `k_large` or `k_arm` carrier (the laser arm); neither for `k_melee`, `k_none` or
///   `k_count`. A melee swing in flight is not counted. Pure.
/// \pre `state.live.slots.current < k_inventory_slot_count`; `side` is `k_left` or `k_right`.
[[nodiscard]] inline bool currentSlotNeedsHand(PlayerState const& state, BodySide side) {
    using Category = weapon::WeaponCategoryType;
    Category const incoming = carrierClass(state.spawn.suit_type, state.spawn.loadout.weapons,
                                           static_cast<InventorySlot>(state.live.slots.current));
    if (side == BodySide::k_right) {
        return incoming == Category::k_small || incoming == Category::k_medium ||
               incoming == Category::k_side_arm;
    }
    return incoming == Category::k_large || incoming == Category::k_arm;
}

/// \brief Whether the just-left slot `slot` returns beside its own flank: true exactly when `slot`
///   is `presentation.previous_slot`, differs from `state.live.slots.current`, is pair-carried
///   (`carrierClass` `k_small` or `k_medium`), and the current slot needs the left hand
///   (`currentSlotNeedsHand(state, k_left)`: a `k_large` or `k_arm` carrier), whose flank the
///   unequip path otherwise hands the gun back on. Then the gun runs its own equip path backwards
///   (`unequipSwingPose`) through the hand-over key beside the right hip, held by the right hand,
///   which the current slot never needs as well. The same rule for both pair classes.
///   Independent of the switch progress. Pure.
/// \pre `slot`, `state.live.slots.current`, `presentation.previous_slot` <
///   `k_inventory_slot_count`.
[[nodiscard]] inline bool returnsBesideOwnFlank(PlayerState const& state,
                                                AgentPresentation const& presentation,
                                                InventorySlot slot) {
    using Category = weapon::WeaponCategoryType;
    auto const index = static_cast<std::size_t>(slot);
    if (presentation.previous_slot == state.live.slots.current ||
        index != presentation.previous_slot)
        return false;
    Category const outgoing =
        carrierClass(state.spawn.suit_type, state.spawn.loadout.weapons, slot);
    if (outgoing != Category::k_small && outgoing != Category::k_medium) return false;
    return currentSlotNeedsHand(state, BodySide::k_left);
}

/// \brief The box of `slot`'s gun at `key`, for its carrier `c =
///   carrierClass(state.spawn.suit_type, state.spawn.loadout.weapons, slot)` (`k_small` or
///   `k_medium`). Half extents `(x, y, z) = weaponFrameVec(weaponFoldedHalfExtents(weapon))` (also
///   the result's). With `T = torsoSkeletonPose(state, aim.frame, motion)` and `b` the key's bone
///   (`k_pelvis` for `k_hand_over` and `k_hand_back`, `k_chest` for `k_stow`): `R`, `F`, `U` the
///   `right`, `forward`, `up` of `T.bones[b]`, `P(o) = restPointOn(suit, T, b, o)`; with the zero
///   motion that is `R = h.right`, `F = h.horizontal`, `U = (0, 0, 1)` exactly and `P(o)` the point
///   `detail::bodyPoint` places at `h` for `o`, within 1e-6 mm (`h =
///   detail::headingBasis(aim.frame)`). With `L = bodyLandmarks(suit)`, `G = suitGeometry(suit)`,
///   `A = G.handover`, `g = weaponGripHalfExtents(weapon)` (`g.forward` its half length, `g.up` its
///   half height) and a box written `{forward, up, right; center}`, the keys are:
///   - `k_stow`, small carrier: `{-R, F, -U; P(0, L.stow_seat - k_stow_gap, G.stow_floor_up
///     + s) - F*y + U*x}` with `s = G.carriers.small_pair.segment_radius + k_stow_gap`: lying
///     across the lower pack pointing left, rolled so its top face lies on the plane `k_stow_gap`
///     behind the stow seat (the drawn back at the pack's top) and its grip and trigger box face
///     back, away from the pack; its lower side (the `right` extent is vertical) `s` above the stow
///     floor (`G.stow_floor_up`, the top of the highest main orb or the pack's bottom, capped 1 mm
///     below the pack's top), so the small pair's first segment, rooted on the stow floor at the
///     pack's side edge, runs under it and every main orb whose top lies below the cap lies below
///     it. Raising the floor by `d` translates the box by `U*d`.
///   - `k_stow`, medium carrier: `{R, -F, -U; P(0, L.stow_seat - k_stow_gap, L.backpack_top -
///     k_medium_stow_drop) - F*y - U*x}`: lying across the upper pack pointing right, its bottom
///     face (grip and trigger box toward the pack, the trigger inside the pack's wider upper part)
///     on the plane `k_stow_gap` behind the stow seat (the drawn back at the pack's top), its top
///     side `k_medium_stow_drop` below the
///     pack's top; not the small stow's mirror image, because only the small stow is rolled
///     grip-back (`ArmGeometry` explains why).
///   - `k_hand_over`: `{-U, F, R; P(A) + R*x - U*b + F*(g.up + k_weapon_trigger_half_extents.up)}`
///     with `b = -weaponTriggerBox(w, category of w)->offset.forward` (the trigger box's distance
///     behind the grip box's centre): muzzle down beside the right hip, its top face forward so the
///     grip and the trigger box face back, its right face outward; its inner (`-right`) face lies
///     on the plane `right = A.right` (outside the drawn hip ball) and the centre of its trigger
///     box (`weaponTriggerBox(weapon, c)`) lies at `forward = A.forward` (the key's `lead` ahead
///     of the hip joints), `up = A.up` (the key's `rise` above their height). Rest clearance:
///     at rest (zero motion, level aim) no point of any part of
///     `weaponPartPoses(K(k_hand_over), w, 0, 1, 0, c)` (folded, its trigger box included) lies
///     inside a part of `bodyPartPoses(state, aim.frame)` other than the human arm kinds
///     (`k_upper_arm`, `k_elbow_joint`, `k_forearm`, `k_hand`), for every gun `w` of the stow set
///     (`armLayoutStows` of animation/arm_layout.hpp: side arm and small on the small carrier,
///     side arm, small and medium on the medium carrier, the ball launcher excepted) on every
///     suit; measured on a 9 x 9 x 9 grid per part, the nearest part is the drawn right
///     hip ball, 24.4, 34.3 and 44.3 mm clear on the light, medium and heavy (the pistol).
///   - `k_hand_back`: `k_hand_over` mirrored across the mirror plane (every `R` component of every
///     axis and of the centre negated, then `right` negated so the box stays right-handed): `{-U,
///     F, R; P(mirroredAcrossRight(A)) - R*x - U*b + F*(g.up + k_weapon_trigger_half_extents.up)}`
///     on the pelvis: muzzle down beside the left hip, grip and trigger box back, its inner face
///     (`+right`, the gun's right side, toward the body) on the plane `right = -A.right` (its outer
///     `-right` face `2 x` farther out), its trigger box centre at `forward = A.forward`, `up =
///     A.up`. Its clearance against the body is `keyViolations`' `k_key_gun_body`
///     (animation/carrier_layout.hpp), measured on the suits' keys.
///   Every key but `k_stow` is the same construction for both carriers
///   (medium guns follow the small-carrier switch rules). Both stows lie on the mirror plane
///   (centre `right == 0`). When the two stowed guns are together taller than the pack less
///   `k_medium_stow_drop` and `s` (`2 x_small + 2 x_medium > (L.backpack_top - G.stow_floor_up)
///   - k_medium_stow_drop - s`) they overlap by the excess: accepted here (on the
///   slim pack up to 199 mm for a disc launcher S under a disc launcher M on the
///   medium, 183 mm on the heavy; the ball launcher, a 310 mm cube, overlaps any medium stow); the
///   thruster layout keeps the stows of `armLayoutStows` apart. Axes unit,
///   orthogonal, `up == cross(right, forward)`. Depends on `aim.frame` through its heading only.
///   Pure.
/// \pre `aim.frame` unit; `slot` is `k_weapon_1..4`, occupied, and carried by `k_small` or
///   `k_medium`; every field of `motion` finite.
/// \detail `motion`: the body's motion; body-attached points and directions follow
///   `torsoSkeletonPose(state, aim.frame, motion)` (chest, or pelvis for the hip keys),
///   world-referenced ones do not. With the zero motion the result is the unmoved pose;
///   every reach and clearance statement above is for the zero
///   motion. Every key is body-attached: with `C` the rigid map that takes the rest chest frame
///   onto the posed one (`C(x) = T.chest.origin + boneDirection(T.chest, the rest chest's axes
///   applied inversely to x - R.chest.origin)`, `R = restSkeletonPose(state, aim.frame)`) and `V`
///   likewise for the pelvis, `k_stow` is `C` of its zero-motion box (centre and axes) and
///   `k_hand_over` and `k_hand_back` are `V` of theirs.
/// \todo ISSUE 26-09-20-12 Throw swing animation plays or pops incorrectly
[[nodiscard]] inline WeaponBoxPose swingKeyframe(PlayerState const& state, WeaponAim const& aim,
                                                 InventorySlot slot, SwingKey key,
                                                 BodyMotion const& motion = {}) {
    weapon::WeaponType const weapon = state.spawn.loadout.weapons[static_cast<std::size_t>(slot)];
    return detail::swingKeyframeFor(
        state, torsoSkeletonPose(state, aim.frame, motion), weapon,
        carrierClass(state.spawn.suit_type, state.spawn.loadout.weapons, slot), key);
}

/// \brief The box of the just-left pair-carried slot `slot` at stow progress `t` (its unequip;
///   callers pass `slotStowProgress`), the same rule for the small and the medium carrier,
///   with `K(key) = swingKeyframe(state, aim, slot, key, motion)`,
///   `G' = firingWeaponPose(state, aim, slot)` (world-referenced, unchanged by `motion`) and
///   `blend = blendWeaponPose`: with the return key `H = K(k_hand_over)` when
///   `returnsBesideOwnFlank(state, presentation, slot)` (its equip path backwards, beside the
///   right hip) and `H
///   = K(k_hand_back)` otherwise (beside the left hip), `blend(G', H, 2t)` for `t <= 1/2` and
///   `blend(H, K(k_stow), 2t - 1)` after. So the box is `G'` at `t = 0`, the return key at `t =
///   1/2` and the stow at `t = 1`, continuous in `t`. Side-arm draw
///   (no hand holds the gun, its pair carries it close to the body
///   from the first frame): when `carrierClass` of `state.live.slots.current` is `k_side_arm`, with
///   `a = slotSwitchDuration(suit, weapons, current) / suit::describe(suit).slot_switch_duration`
///   (the side-arm draw's share of the stow), the equip path backwards compressed so the gun
///   reaches the hand-over key while the side arm is drawn: `blend(G', K(k_hand_over), t / a)`
///   for `t <= a`, `blend(K(k_hand_over), K(k_stow), (t - a) / (1 - a))` after; this rule wins
///   over the two above. `t` is not clamped by this function (the blends clamp). Pure.
/// \pre `aim.frame` unit; `slot` is `k_weapon_1..4`, occupied and carried by `k_small` or
///   `k_medium`; `state.live.slots.current`, `presentation.previous_slot` <
///   `k_inventory_slot_count`; every field of `motion` finite.
/// \detail `motion`: the body's motion; body-attached points and directions follow
///   `torsoSkeletonPose(state, aim.frame, motion)` (chest, or pelvis for the hip keys),
///   world-referenced ones do not. With the zero motion the result is the unmoved pose;
///   every reach and clearance statement above is for the zero
///   motion. Each end of every blend is computed in its own frame and the blend is unchanged.
[[nodiscard]] inline WeaponBoxPose unequipSwingPose(PlayerState const& state,
                                                    AgentPresentation const& presentation,
                                                    WeaponAim const& aim, InventorySlot slot,
                                                    double t, BodyMotion const& motion = {}) {
    WeaponBoxPose const held_as_if_current = firingWeaponPose(state, aim, slot);
    WeaponBoxPose const stow = swingKeyframe(state, aim, slot, SwingKey::k_stow, motion);
    auto const current = static_cast<InventorySlot>(state.live.slots.current);
    if (carrierClass(state.spawn.suit_type, state.spawn.loadout.weapons, current) ==
        weapon::WeaponCategoryType::k_side_arm) {
        WeaponBoxPose const hand_over =
            swingKeyframe(state, aim, slot, SwingKey::k_hand_over, motion);
        double const a = static_cast<double>(toNanos(slotSwitchDuration(
                             state.spawn.suit_type, state.spawn.loadout.weapons, current))) /
                         static_cast<double>(
                             toNanos(suit::describe(state.spawn.suit_type).slot_switch_duration));
        if (t <= a) return blendWeaponPose(held_as_if_current, hand_over, t / a);
        return blendWeaponPose(hand_over, stow, (t - a) / (1.0 - a));
    }
    SwingKey const return_key = returnsBesideOwnFlank(state, presentation, slot)
                                    ? SwingKey::k_hand_over
                                    : SwingKey::k_hand_back;
    WeaponBoxPose const key = swingKeyframe(state, aim, slot, return_key, motion);
    if (t <= 0.5) return blendWeaponPose(held_as_if_current, key, 2.0 * t);
    return blendWeaponPose(key, stow, 2.0 * t - 1.0);
}

}  // namespace unbound
