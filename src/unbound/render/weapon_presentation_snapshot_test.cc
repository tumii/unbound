#include <cstdint>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/core/types.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/physics/melee_table.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/render/melee_trail.hpp"
#include "src/unbound/sync/serialization.hpp"

// Moved out of net/net_session_test.cc (ISSUES.md "Weapon-models-2 leftovers" (d)): net/ tests
// should not depend on render/, and reaching render:melee_trail from net/ also meant the test
// pulled in server/client, which structurally depend on physics:sim -- something no render/
// target may reach even test-only (scripts/check_structural_deps.sh's assertion 5). The property
// under test needs neither: it is that `serializeWorldState`/`deserializeWorldState` (sync's own
// wire codec) preserve every field `weaponBoxPoses`/`buildMeleeTrail` (render's own presentation)
// read, so a decoded snapshot renders the identical swap/swing presentation as the state it was
// encoded from -- exercised directly here instead of through a live server/client session.
namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

TEST(WeaponPresentationSnapshotTest, SlotSwitchAndMeleeSwingPosesSurviveAWorldStateRoundTrip) {
    MeleeSpec const& spec = meleeSpec(WeaponType::k_melee);

    PlayerState state;
    state.suit_type = SuitType::k_medium;
    state.weapons[static_cast<std::size_t>(InventorySlot::k_sidearm)] = WeaponType::k_pistol;
    state.weapons[static_cast<std::size_t>(InventorySlot::k_small)] = WeaponType::k_shotgun;
    state.current_slot = static_cast<std::uint8_t>(InventorySlot::k_small);
    state.previous_slot = static_cast<std::uint8_t>(InventorySlot::k_sidearm);
    state.slot_switch_ticks = 5;  // mid-swap: previous_slot and current_slot both live
    state.melee_cooldown_remaining = spec.cooldown - NanosecondI64{toNanos(spec.swing) / 2 * ns};

    WorldState world;
    world.agents.push_back(state);
    std::vector<std::byte> const bytes = serializeWorldState(world);
    WorldState const round_tripped = deserializeWorldState(bytes);
    ASSERT_EQ(round_tripped.agents.size(), 1u);
    PlayerState const& decoded = round_tripped.agents.front();

    EXPECT_EQ(decoded.current_slot, state.current_slot);
    EXPECT_EQ(decoded.previous_slot, state.previous_slot);
    EXPECT_EQ(decoded.slot_switch_ticks, state.slot_switch_ticks);
    EXPECT_EQ(decoded.melee_cooldown_remaining, state.melee_cooldown_remaining);

    Vec3<double> const aim_dir{1.0, 0.0, 0.0};
    auto const original_poses = weaponBoxPoses(state, aim_dir);
    auto const decoded_poses = weaponBoxPoses(decoded, aim_dir);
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

}  // namespace
}  // namespace unbound
