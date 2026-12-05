/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <cstdint>
#include <numbers>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/animation/arm_pose.hpp"
#include "src/unbound/animation/weapon_motion.hpp"
#include "src/unbound/render/melee_trail.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/melee_table.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/world.hpp"

// Lives here rather than in net/: net/ tests should not
// depend on render/, and reaching render:melee_trail from net/ also meant the test pulled in
// server/client, which structurally depend on physics:sim -- something no render/ target may reach
// even test-only (scripts/check_structural_deps.sh's assertion 5). The property under test needs
// neither: it is that `serializeWorldState`/`deserializeWorldState` (sync's own wire codec)
// preserve every state field `weaponBoxPoses`/`buildMeleeTrail` (render's own presentation) read,
// so a decoded snapshot renders, with the receiver's own presentation (the previous slot never
// rides the wire), the identical swap/swing presentation as the state it was encoded from --
// exercised directly here instead of through a live server/client session.
namespace unbound {
namespace {

// The tick every pose below is evaluated at.
constexpr TickPoint k_now = tickFromNanos(1'000'000'000);

// The swap animation's length in ticks for `suit`: its `slot_switch_duration` over one tick.
int switchTicks(suit::SuitType suit) {
    return static_cast<int>(toNanos(suit::describe(suit).slot_switch_duration) / k_physics_tick_ns);
}

// A swap stamp that leaves `ticks_left` ticks of `suit`'s swap animation at `k_now` (0 = finished).
std::optional<TickPoint> switchStampWithTicksLeft(suit::SuitType suit, int ticks_left) {
    return k_now -
           static_cast<std::int64_t>(switchTicks(suit) - ticks_left) * k_physics_tick_ns * ns;
}

using namespace mp_units::si::unit_symbols;

TEST(WeaponPresentationSnapshotTest, SlotSwitchAndMeleeSwingPosesSurviveAWorldStateRoundTrip) {
    weapon::Melee const& spec = meleeOf(weapon::WeaponType::k_sword);

    PlayerState state;
    state.spawn.suit_type = suit::SuitType::k_medium;
    state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] =
        weapon::WeaponType::k_pistol;
    state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        weapon::WeaponType::k_shotgun;
    state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
    AgentPresentation presentation;
    presentation.previous_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    state.live.slots.switched_at = switchStampWithTicksLeft(
        state.spawn.suit_type, 5);  // mid-swap: previous_slot and current_slot both live
    state.live.melee.cooldown_remaining =
        meleeCooldown(weapon::WeaponType::k_sword) - NanosecondI64{toNanos(spec.swing) / 2 * ns};

    WorldState world;
    world.agents.push_back(state);
    // Loadouts reach a client through the Welcome / k_agent_loadouts, never an ordinary snapshot;
    // this round trip carries them the way the Welcome does.
    std::vector<std::byte> const bytes =
        serializeWorldState(world, SnapshotSections::k_full | SnapshotSections::k_loadouts);
    WorldState const round_tripped = deserializeWorldState(bytes);
    ASSERT_EQ(round_tripped.agents.size(), 1u);
    PlayerState const& decoded = round_tripped.agents.front();

    EXPECT_EQ(decoded.live.slots.current, state.live.slots.current);
    EXPECT_EQ(decoded.live.slots.switched_at, state.live.slots.switched_at);
    EXPECT_EQ(decoded.live.melee.cooldown_remaining, state.live.melee.cooldown_remaining);

    auto const original_poses = weaponBoxPoses(state, weaponAimOf(state), k_now, {}, presentation);
    auto const decoded_poses =
        weaponBoxPoses(decoded, weaponAimOf(decoded), k_now, {}, presentation);
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        ASSERT_EQ(original_poses[i].has_value(), decoded_poses[i].has_value());
        if (!original_poses[i].has_value()) continue;
        EXPECT_EQ(original_poses[i]->center.x, decoded_poses[i]->center.x);
        EXPECT_EQ(original_poses[i]->center.y, decoded_poses[i]->center.y);
        EXPECT_EQ(original_poses[i]->center.z, decoded_poses[i]->center.z);
    }

    auto const original_trail = render::buildMeleeTrail(state);
    auto const decoded_trail = render::buildMeleeTrail(decoded);
    ASSERT_EQ(original_trail.size(), decoded_trail.size());
    for (std::size_t i = 0; i < original_trail.size(); ++i) {
        EXPECT_EQ(original_trail[i].alpha, decoded_trail[i].alpha);
        EXPECT_EQ(original_trail[i].pose.center.x, decoded_trail[i].pose.center.x);
    }
}

// The round trip also preserves the weapon-parts/ spin-angle/arm poses
// (weaponPartPoses/chaingunSpinAngle/armPose), all pure functions of PlayerState alone -- and the
// wire's own look drives the held box's aim exactly like the live ego's look direction would
// (weaponAimOf), an end-to-end exercise of every entry point the app actually uses to draw a remote
// agent.
TEST(WeaponPresentationSnapshotTest, WeaponPartsSpinAngleAndArmPoseSurviveAWorldStateRoundTrip) {
    PlayerState state;
    state.spawn.suit_type = suit::SuitType::k_heavy;
    state.spawn.loadout.weapons = defaultLoadout(suit::SuitType::k_heavy).weapons;
    state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)] =
        weapon::WeaponType::k_chaingun_l;
    state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_4);
    state.live.slots.cooldown_remaining[static_cast<std::size_t>(InventorySlot::k_weapon_4)] =
        weapon::describe(weapon::WeaponType::k_chaingun_l).cooldown / 2;
    state.live.look.view_yaw = yawToQuantum(std::numbers::pi_v<double> / 2.0);
    state.live.arm.cooldown_remaining =
        weapon::describe(weapon::k_default_arm_throw).cooldown - 60'000'000 * ns;

    WorldState world;
    world.agents.push_back(state);
    WorldState const round_tripped = deserializeWorldState(
        serializeWorldState(world, SnapshotSections::k_full | SnapshotSections::k_loadouts));
    ASSERT_EQ(round_tripped.agents.size(), 1u);
    PlayerState const& decoded = round_tripped.agents.front();

    WeaponAim const original_aim = weaponAimOf(state);
    WeaponAim const decoded_aim = weaponAimOf(decoded);
    EXPECT_NEAR(original_aim.frame.x, decoded_aim.frame.x, 1e-12);
    EXPECT_NEAR(original_aim.frame.y, decoded_aim.frame.y, 1e-12);
    EXPECT_NEAR(original_aim.frame.z, decoded_aim.frame.z, 1e-12);

    auto const current_slot = static_cast<InventorySlot>(state.live.slots.current);
    WeaponBoxPose const original_box =
        *weaponBoxPoses(state, original_aim, k_now)[static_cast<std::size_t>(current_slot)];
    WeaponBoxPose const decoded_box =
        *weaponBoxPoses(decoded, decoded_aim, k_now)[static_cast<std::size_t>(current_slot)];
    WeaponBoxPose const firing = firingWeaponPose(state, original_aim, current_slot);
    EXPECT_NEAR(original_box.forward.x, firing.forward.x, 1e-9);
    EXPECT_NEAR(original_box.forward.y, firing.forward.y, 1e-9);
    EXPECT_NEAR(original_box.forward.z, firing.forward.z, 1e-9);

    double const original_spin =
        chaingunSpinAngle(state, AgentPresentation{}, current_slot, world.tick);
    double const decoded_spin =
        chaingunSpinAngle(decoded, AgentPresentation{}, current_slot, world.tick);
    EXPECT_DOUBLE_EQ(original_spin, decoded_spin);

    WeaponPartPoses const original_parts =
        weaponPartPoses(original_box, weapon::WeaponType::k_chaingun_l, original_spin, 0.0, 0.0,
                        weapon::describe(weapon::WeaponType::k_chaingun_l).category);
    WeaponPartPoses const decoded_parts =
        weaponPartPoses(decoded_box, weapon::WeaponType::k_chaingun_l, decoded_spin, 0.0, 0.0,
                        weapon::describe(weapon::WeaponType::k_chaingun_l).category);
    ASSERT_EQ(original_parts.count, decoded_parts.count);
    for (std::size_t i = 0; i < original_parts.count; ++i) {
        EXPECT_EQ(original_parts.parts[i].shape, decoded_parts.parts[i].shape);
        EXPECT_EQ(original_parts.parts[i].pose.center.x, decoded_parts.parts[i].pose.center.x);
        EXPECT_EQ(original_parts.parts[i].pose.center.y, decoded_parts.parts[i].pose.center.y);
        EXPECT_EQ(original_parts.parts[i].pose.center.z, decoded_parts.parts[i].pose.center.z);
    }

    ArmPose const original_arm = armPose(state, original_aim, k_now, {});
    ArmPose const decoded_arm = armPose(decoded, decoded_aim, k_now, {});
    ASSERT_EQ(original_arm.segment_count, decoded_arm.segment_count);
    for (std::size_t i = 0; i <= original_arm.segment_count; ++i) {
        EXPECT_EQ(original_arm.joint[i].x, decoded_arm.joint[i].x);
        EXPECT_EQ(original_arm.joint[i].y, decoded_arm.joint[i].y);
        EXPECT_EQ(original_arm.joint[i].z, decoded_arm.joint[i].z);
    }
}

}  // namespace
}  // namespace unbound
