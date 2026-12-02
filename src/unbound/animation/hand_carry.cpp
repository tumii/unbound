/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/animation/hand_carry.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/grip_point.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/animation/weapon_blend.hpp"
#include "src/unbound/animation/weapon_progress.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/hand_carry_slot.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"

namespace unbound {

namespace {

/// \brief The chest bone of `pose`.
BoneFrame const& chestOf(SkeletonPose const& pose) {
    return pose.bones[toUnderlying(Bone::k_chest)];
}

/// \brief `v` turned about the unit axis `k` by the angle of cosine `c` and sine `s`
///   (right-handed, Rodrigues).
template <typename Q>
Vec3<Q> turnedAbout(Vec3<Q> const& v, Vec3<double> const& k, double c, double s) {
    return (v * c) + (cross(k, v) * s) + (k * (dot(k, v) * (1.0 - c)));
}

/// \brief The direction `v` carried from the frame `from` onto the frame `to`.
template <typename Q>
Vec3<Q> carriedDirection(BoneFrame const& from, BoneFrame const& to, Vec3<Q> const& v) {
    return (to.right * dot(from.right, v)) + (to.forward * dot(from.forward, v)) +
           (to.up * dot(from.up, v));
}

}  // namespace

double handPutAwayProgress(PlayerState const& state, TickPoint now) {
    if (!state.live.slots.switched_at.has_value()) return 1.0;
    double const elapsed = static_cast<double>(toNanos(now - *state.live.slots.switched_at));
    double const duration =
        static_cast<double>(toNanos(suit::describe(state.spawn.suit_type).slot_switch_duration));
    return std::clamp(elapsed / duration, 0.0, 1.0);
}

WeaponBoxPose handCarryPose(PlayerState const& state, WeaponAim const& aim, InventorySlot slot,
                            BodyMotion const& motion) {
    weapon::WeaponType const w = state.spawn.loadout.weapons[static_cast<std::size_t>(slot)];
    BoneFrame const rest_chest = chestOf(restSkeletonPose(state, aim.frame));
    BoneFrame const chest = chestOf(torsoSkeletonPose(state, aim.frame, motion));
    WeaponBoxPose const held =
        firingWeaponPose(state, WeaponAim{rest_chest.forward, aim.target}, slot);
    Vec3<Length> const grip = gripPalmPoint(held, w, state.spawn.suit_type, BodySide::k_right);
    double const tilt_rad = -k_hand_carry_tilt_deg * std::numbers::pi / 180.0;
    double const c = std::cos(tilt_rad);
    double const s = std::sin(tilt_rad);
    Vec3<double> const& axis = rest_chest.right;
    Vec3<Length> const offset =
        (rest_chest.right * (k_hand_carry_lateral_mm * mm)) -
        (rest_chest.forward * (k_hand_carry_back_mm * mm)) -
        (rest_chest.up * (handCarryDropMm(holdClassForSlot(state.spawn.suit_type, slot,
                                                           state.spawn.loadout.weapons)) *
                          mm));
    Vec3<Length> const rest_center = grip + turnedAbout(held.center - grip, axis, c, s) + offset;
    return WeaponBoxPose{
        chest.origin + carriedDirection(rest_chest, chest, rest_center - rest_chest.origin),
        carriedDirection(rest_chest, chest, turnedAbout(held.forward, axis, c, s)),
        carriedDirection(rest_chest, chest, turnedAbout(held.right, axis, c, s)),
        carriedDirection(rest_chest, chest, turnedAbout(held.up, axis, c, s)), held.half_extents};
}

std::optional<HandCarryBox> handCarryBox(PlayerState const& state, WeaponAim const& aim,
                                         TickPoint now, BodyMotion const& motion,
                                         AgentPresentation const& presentation) {
    if (std::optional<InventorySlot> const kept = carriedHandSlot(state, presentation)) {
        WeaponBoxPose const carry = handCarryPose(state, aim, *kept, motion);
        double const t_out = slotStowProgress(state, presentation, now);
        if (presentation.previous_slot == static_cast<std::uint8_t>(*kept) && t_out < 1.0) {
            return HandCarryBox{*kept,
                                blendWeaponPose(firingWeaponPose(state, aim, *kept), carry, t_out)};
        }
        return HandCarryBox{*kept, carry};
    }
    if (!drawnFromCarry(state, presentation)) return std::nullopt;
    double const t = slotSwitchProgress(state, now);
    if (t >= 1.0) return std::nullopt;
    auto const current = static_cast<InventorySlot>(state.live.slots.current);
    return HandCarryBox{current, blendWeaponPose(handCarryPose(state, aim, current, motion),
                                                 heldWeaponPose(state, aim), t)};
}

}  // namespace unbound
