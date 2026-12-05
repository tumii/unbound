/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/animation/large_arm_pose.hpp"

#include <array>
#include <cstddef>
#include <optional>

#include "src/unbound/animation/arm_ready_pose.hpp"
#include "src/unbound/animation/arm_rig.hpp"
#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/animation/weapon_progress.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/slot.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"

namespace unbound {

std::optional<LargeArmPose> largeArmPose(PlayerState const& state, WeaponAim const& aim,
                                         TickPoint now, BodyMotion const& motion,
                                         AgentPresentation const& presentation) {
    CarrierArmGeometry const& large = suitGeometry(state.spawn.suit_type).carriers.large_arm;
    if (large.segment_count == 0) return std::nullopt;
    std::optional<std::size_t> slot;
    for (std::size_t i = static_cast<std::size_t>(InventorySlot::k_weapon_1);
         i <= static_cast<std::size_t>(InventorySlot::k_weapon_4); ++i) {
        if (carrierClass(state.spawn.suit_type, state.spawn.loadout.weapons,
                         static_cast<InventorySlot>(i)) == weapon::WeaponCategoryType::k_large) {
            slot = i;
            break;
        }
    }
    LargeArmPose pose{.joint = {},
                      .segment_radius = MilliMeterF64{large.segment_radius},
                      .holding = slot.has_value()};
    if (slot.has_value()) {
        double const progress = slotSwitchProgress(state, now);
        double const stow_progress = slotStowProgress(state, presentation, now);
        bool const leaving = presentation.previous_slot != state.live.slots.current &&
                             *slot == presentation.previous_slot && stow_progress < 1.0;
        double const draw = speedLanceOut(state)                ? 0.0
                            : *slot == state.live.slots.current ? progress
                            : leaving                           ? 1.0 - stow_progress
                                                                : 0.0;
        ArmReadyPose const ready =
            armReadyPose(state, aim, -1.0, state.spawn.loadout.weapons[*slot], draw, motion);
        pose.joint = {ready.joint[0], ready.joint[1], ready.joint[2]};
        return pose;
    }
    SkeletonPose const skeleton = torsoSkeletonPose(state, aim.frame, motion);
    BoneFrame const& chest = skeleton.bones[toUnderlying(Bone::k_chest)];
    std::array<Vec3<Length>, 4> const idle =
        armForward(weaponArmRoot(state, aim.frame, -1.0, motion), chest,
                   armKeyframeDirections(ArmKeyframe::k_weapon_idle, state.spawn.suit_type, -1.0),
                   detail::weaponArmSegmentLengths(state.spawn.suit_type), 2);
    pose.joint = {idle[0], idle[1], idle[2]};
    return pose;
}

}  // namespace unbound
