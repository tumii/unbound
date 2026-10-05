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

/// \brief The named boxes of a pair-carried gun's switch path (PLAN-weapon-stow-and-equip):
///   `k_stow` lying flat across the back, `k_hip_down` pointing down beside the hip,
///   `k_hand_over` pointing ahead beside the flank where a hand takes it, `k_front_turned` turned
///   to point across to the other side, `k_hand_back` pointing back beside the other flank where
///   the carrier takes it back, `k_hip_up` pointing up beside the other hip.
enum class SwingKey : std::uint8_t {
    k_stow,
    k_hip_down,
    k_hand_over,
    k_front_turned,
    k_hand_back,
    k_hip_up
};

namespace detail {

/// \brief `swingKeyframe` for a gun of half extents `half_extents` on the carrier `carrier` (the
///   medium keys for `k_medium`, the small keys for every other class), placed on `torso` (a
///   `torsoSkeletonPose` of `state`): `k_hip_down` and `k_hip_up` on its pelvis bone, every other
///   key on its chest bone.
/// \pre `torso` a pose of `state`'s suit.
[[nodiscard]] inline WeaponBoxPose swingKeyframeFor(PlayerState const& state,
                                                    SkeletonPose const& torso,
                                                    Vec3<Length> const& half_extents,
                                                    weapon::WeaponCategoryType carrier,
                                                    SwingKey key) {
    Bone const bone =
        key == SwingKey::k_hip_down || key == SwingKey::k_hip_up ? Bone::k_pelvis : Bone::k_chest;
    BoneFrame const& frame = torso.bones[toUnderlying(bone)];
    SuitGeometry const& geometry = suitGeometry(state.suit_type);
    BodyLandmarks const land = bodyLandmarks(geometry.body_proportions);
    double const x = half_extents.x.numerical_value_in(mm);
    double const y = half_extents.y.numerical_value_in(mm);
    double const z = half_extents.z.numerical_value_in(mm);
    bool const medium = carrier == weapon::WeaponCategoryType::k_medium;
    Vec3<double> const r{1.0, 0.0, 0.0};
    Vec3<double> const f{0.0, 1.0, 0.0};
    Vec3<double> const u{0.0, 0.0, 1.0};
    Vec3<double> forward{};
    Vec3<double> up{};
    Vec3<double> right{};
    FrameOffsetMm anchor{};
    Vec3<double> offset{};
    bool mirror = medium;
    switch (key) {
        case SwingKey::k_stow: {
            mirror = false;
            anchor = {.right = 0 * mm, .forward = land.backpack_rear - k_stow_gap, .up = {}};
            if (medium) {
                forward = r;
                up = f * -1.0;
                right = u * -1.0;
                anchor.up = land.backpack_top - k_medium_stow_drop;
                offset = f * -y - u * x;
            } else {
                forward = r * -1.0;
                up = f;
                right = u * -1.0;
                anchor.up =
                    land.backpack_bottom + geometry.carriers.small_pair.segment_radius + k_stow_gap;
                offset = f * -y + u * x;
            }
            break;
        }
        case SwingKey::k_hip_down:
            forward = u * -1.0;
            up = r;
            right = f * -1.0;
            anchor = geometry.swing;
            offset = r * y;
            break;
        case SwingKey::k_hand_over:
            forward = f;
            up = u;
            right = r;
            anchor = geometry.handover;
            offset = r * x;
            break;
        case SwingKey::k_front_turned:
            forward = r * -1.0;
            up = u;
            right = f;
            anchor = mirroredAcrossRight(geometry.handover);
            offset = r * -z;
            break;
        case SwingKey::k_hand_back:
            forward = f * -1.0;
            up = u;
            right = r * -1.0;
            anchor = mirroredAcrossRight(geometry.handover);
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
    if (mirror) {
        forward.x = -forward.x;
        up.x = -up.x;
        right.x = -right.x;
        right = right * -1.0;
        offset.x = -offset.x;
        anchor = mirroredAcrossRight(anchor);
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
///   `k_small` (it reaches for the hand-over key) or `k_side_arm` carrier (it draws the side arm),
///   the left hand for a `k_medium` (it catches the gun), `k_large` or `k_arm` carrier (the laser
///   arm); neither for `k_melee`, `k_none` or `k_count`. A melee swing in flight is not counted.
///   Pure.
/// \pre `state.slots.current < k_inventory_slot_count`; `side` is `k_left` or `k_right`.
[[nodiscard]] inline bool currentSlotNeedsHand(PlayerState const& state, BodySide side) {
    using Category = weapon::WeaponCategoryType;
    Category const incoming = carrierClass(state.suit_type, state.loadout.weapons,
                                           static_cast<InventorySlot>(state.slots.current));
    if (side == BodySide::k_right) {
        return incoming == Category::k_small || incoming == Category::k_side_arm;
    }
    return incoming == Category::k_medium || incoming == Category::k_large ||
           incoming == Category::k_arm;
}

/// \brief Whether the just-left slot `slot` returns beside its own flank (fix rounds 1 and 3,
///   orchestrator decisions 2026-09-29): true exactly when `slot` is `state.slots.previous`,
///   differs from `state.slots.current`, is pair-carried (`carrierClass` `k_small` or `k_medium`),
///   and the current slot needs the human hand on the flank its unequip path hands it back on
///   (`currentSlotNeedsHand`: the left hand for a small gun, whose unequip path ends beside the
///   left flank; the right hand for a medium gun). Then the gun runs its own equip path backwards
///   (`unequipSwingPose`) beside its own flank, held by the hand on that side, which the current
///   slot never needs as well: in a direct small<->medium switch the two guns pass on opposite
///   sides of the body. Independent of the switch progress. Pure.
/// \pre `slot`, `state.slots.current`, `state.slots.previous` < `k_inventory_slot_count`.
[[nodiscard]] inline bool returnsBesideOwnFlank(PlayerState const& state, InventorySlot slot) {
    using Category = weapon::WeaponCategoryType;
    auto const index = static_cast<std::size_t>(slot);
    if (state.slots.previous == state.slots.current || index != state.slots.previous) return false;
    Category const outgoing = carrierClass(state.suit_type, state.loadout.weapons, slot);
    if (outgoing == Category::k_small) return currentSlotNeedsHand(state, BodySide::k_left);
    if (outgoing == Category::k_medium) return currentSlotNeedsHand(state, BodySide::k_right);
    return false;
}

/// \brief The box of `slot`'s gun at `key`, for its carrier `c = carrierClass(state.suit_type,
///   state.loadout.weapons, slot)` (`k_small` or `k_medium`). Half extents `(x, y, z) =
///   weaponFrameVec(weaponFoldedHalfExtents(weapon))` (also the result's). With `T =
///   torsoSkeletonPose(state, aim.frame, motion)` and `b` the key's bone (`k_pelvis` for
///   `k_hip_down` and `k_hip_up`, `k_chest` for every other key): `R`, `F`, `U` the `right`,
///   `forward`, `up` of `T.bones[b]`, `P(o) = restPointOn(suit, T, b, o)`; with the zero motion
///   that is `R = h.right`, `F = h.horizontal`, `U = (0, 0, 1)` exactly and `P(o)` the
///   point `detail::bodyPoint` places at `h` for `o`, within 1e-6 mm (`h =
///   detail::headingBasis(aim.frame)`). With `L = bodyLandmarks(suit)`, `G = suitGeometry(suit)`
///   and a box written `{forward, up, right; center}`, the small carrier's keys are:
///   - `k_stow`: `{-R, F, -U; P(0, L.backpack_rear - k_stow_gap, L.backpack_bottom + s) - F*y +
///     U*x}` with `s = G.carriers.small_pair.segment_radius + k_stow_gap`: lying across the lower
///     pack pointing left, rolled so its top face lies on the plane `k_stow_gap` behind the pack's
///     rear face and its grip and trigger box face back, away from the pack; its lower side (the
///     `right` extent is vertical) `s` above the pack's bottom, so the small pair's first segment,
///     rooted on the pack's bottom side edge, runs under it (fix round 2).
///   - `k_hip_down`: `{-U, R, -F; P(G.swing) + R*y}`: pointing down beside the right hip, top face
///     outward, its bottom face on the swing anchor's plane.
///   - `k_hand_over`: `{F, U, R; P(G.handover) + R*x}`: pointing ahead beside the right flank,
///     upright, its inner (left) face on the hand-over plane.
///   - `k_front_turned`: `{-R, U, F; P(mirroredAcrossRight(G.handover)) - R*z}`: turned to point
///     left, its rear face at the left flank's hand-over point.
///   - `k_hand_back`: `{-F, U, -R; P(mirroredAcrossRight(G.handover)) - R*x}`: pointing back beside
///     the left flank, its inner face on the mirrored hand-over plane.
///   - `k_hip_up`: `{U, -R, -F; P(mirroredAcrossRight(G.swing)) - R*y}`: pointing up beside the
///     left hip, top face outward, its bottom face on the mirrored swing plane.
///   The medium carrier's keys other than `k_stow` are the small ones mirrored across the mirror
///   plane: every `R` component of every axis and of the centre negated (anchors
///   `mirroredAcrossRight`), then `right` negated so the box stays right-handed. Its `k_stow` is
///   `{R, -F, -U; P(0, L.backpack_rear - k_stow_gap, L.backpack_top - k_medium_stow_drop) - F*y -
///   U*x}`: lying across the upper pack pointing right, its bottom face (grip and trigger box
///   toward the pack, the trigger inside the pack's wider upper part) on the plane `k_stow_gap`
///   behind the pack, its top side `k_medium_stow_drop` below the pack's top; not the small stow's
///   mirror image, because only the small stow is rolled grip-back (`ArmGeometry` explains why).
///   Both stows lie on the mirror plane (centre `right == 0`). When the two stowed guns are
///   together taller than the pack less `k_medium_stow_drop` and `s` (`2 x_small + 2 x_medium >
///   (L.backpack_top - L.backpack_bottom) - k_medium_stow_drop - s`) they overlap by the excess:
///   accepted (on the PLAN-thruster-orbs slim pack up to 199 mm for a disc launcher S under a disc
///   launcher M on the medium, 183 mm on the heavy; the ball launcher, a 310 mm cube, overlaps any
///   medium stow). Axes unit, orthogonal, `up == cross(right, forward)`. Depends on `aim.frame`
///   through its heading only. Pure.
/// \pre `aim.frame` unit; `slot` is `k_weapon_1..4`, occupied, and carried by `k_small` or
///   `k_medium`; every field of `motion` finite.
/// \detail `motion`: the body's motion; body-attached points and directions follow
///   `torsoSkeletonPose(state, aim.frame, motion)` (chest, or pelvis for the hip keys),
///   world-referenced ones do not. With the zero motion the result is what the function returned
///   before this parameter existed; every reach and clearance statement above is for the zero
///   motion. Every key is body-attached: with `C` the rigid map that takes the rest chest frame
///   onto the posed one (`C(x) = T.chest.origin + boneDirection(T.chest, the rest chest's axes
///   applied inversely to x - R.chest.origin)`, `R = restSkeletonPose(state, aim.frame)`) and `V`
///   likewise for the pelvis, `k_stow`, `k_hand_over`, `k_front_turned` and `k_hand_back` are `C`
///   of their zero-motion boxes (centre and axes) and `k_hip_down` and `k_hip_up` are `V` of
///   theirs.
[[nodiscard]] inline WeaponBoxPose swingKeyframe(PlayerState const& state, WeaponAim const& aim,
                                                 InventorySlot slot, SwingKey key,
                                                 BodyMotion const& motion = {}) {
    weapon::WeaponType const weapon = state.loadout.weapons[static_cast<std::size_t>(slot)];
    return detail::swingKeyframeFor(state, torsoSkeletonPose(state, aim.frame, motion),
                                    weaponFrameVec(weaponFoldedHalfExtents(weapon)),
                                    carrierClass(state.suit_type, state.loadout.weapons, slot),
                                    key);
}

/// \brief The box of the just-left pair-carried slot `slot` at stow progress `t` (its unequip;
///   callers pass `slotStowProgress`),
///   with `K(key) = swingKeyframe(state, aim, slot, key, motion)`, `G' = firingWeaponPose(state,
///   aim, slot)` (world-referenced, unchanged by `motion`) and `blend = blendWeaponPose`: when
///   `returnsBesideOwnFlank(state, slot)`, its equip path backwards: `blend(G', K(k_hand_over),
///   2t)` for `t <= 1/2`, `blend(K(k_hand_over), K(k_hip_down), 4t - 2)` for `1/2 < t <= 3/4`,
///   `blend(K(k_hip_down), K(k_stow), 4t - 3)` after; otherwise the unequip path: `blend(G',
///   K(k_front_turned), 4t)` for `t <= 1/4`, `blend(K(k_front_turned), K(k_hand_back), 4t - 1)` for
///   `1/4 < t <= 1/2`, `blend(K(k_hand_back), K(k_hip_up), 4t - 2)` for `1/2 < t <= 3/4`,
///   `blend(K(k_hip_up), K(k_stow), 4t - 3)` after. Side-arm draw (PLAN-weapon-readiness round 1:
///   no hand holds the gun, its pair carries it close to the body from the first frame): when
///   `carrierClass` of `state.slots.current` is `k_side_arm`, with `a = slotSwitchDuration(suit,
///   weapons, current) / suit::describe(suit).slot_switch_duration` (the side-arm draw's share of
///   the stow) and `b = (1 - a) / 2`, the equip path backwards compressed so the gun reaches the
///   hand-over key while the side arm is drawn: `blend(G', K(k_hand_over), t / a)` for `t <= a`,
///   `blend(K(k_hand_over), K(k_hip_down), (t - a) / b)` for `a < t <= a + b`, `blend(
///   K(k_hip_down), K(k_stow), (t - a - b) / b)` after; this rule wins over the two above. `t` is
///   not clamped by this function (the blends clamp). Pure.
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
        WeaponBoxPose const hip_down =
            swingKeyframe(state, aim, slot, SwingKey::k_hip_down, motion);
        double const a =
            static_cast<double>(
                toNanos(slotSwitchDuration(state.suit_type, state.loadout.weapons, current))) /
            static_cast<double>(toNanos(suit::describe(state.suit_type).slot_switch_duration));
        double const b = (1.0 - a) / 2.0;
        if (t <= a) return blendWeaponPose(held_as_if_current, hand_over, t / a);
        if (t <= a + b) return blendWeaponPose(hand_over, hip_down, (t - a) / b);
        return blendWeaponPose(hip_down, stow, (t - a - b) / b);
    }
    if (returnsBesideOwnFlank(state, slot)) {
        WeaponBoxPose const hand_over =
            swingKeyframe(state, aim, slot, SwingKey::k_hand_over, motion);
        WeaponBoxPose const hip_down =
            swingKeyframe(state, aim, slot, SwingKey::k_hip_down, motion);
        if (t <= 0.5) return blendWeaponPose(held_as_if_current, hand_over, 2.0 * t);
        if (t <= 0.75) return blendWeaponPose(hand_over, hip_down, 4.0 * t - 2.0);
        return blendWeaponPose(hip_down, stow, 4.0 * t - 3.0);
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
