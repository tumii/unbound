/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Smoke: two `select_slot` intents a few ticks apart through stepWorld, the presentation folded
// with foldWorldPresentation as the app does; the interrupted draw is recorded turned back and
// the record survives a k_presentation snapshot round trip.

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <optional>

#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/presentation_fold.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

using suit::SuitType;
using weapon::WeaponType;

constexpr std::uint64_t k_id = 4;
constexpr std::uint8_t k_side = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
constexpr std::uint8_t k_small = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
constexpr std::uint8_t k_medium = static_cast<std::uint8_t>(InventorySlot::k_weapon_3);
constexpr int k_gap_ticks = 2;
constexpr int k_settle_ticks = 60;

SlotWeapons mediumWeapons() {
    SlotWeapons w{};
    w.fill(WeaponType::k_none);
    w[static_cast<std::size_t>(InventorySlot::k_melee)] = WeaponType::k_sword;
    w[k_side] = WeaponType::k_pistol;
    w[k_small] = WeaponType::k_chaingun_s;
    w[k_medium] = WeaponType::k_chaingun_m;
    return w;
}

/// A medium standing on the floor with sword, pistol, chaingun_s and chaingun_m, on the small gun.
WorldState start() {
    PlayerState a = makeAgent(0.0, 0.0, k_id, SuitType::k_medium);
    a.spawn.loadout.weapons = mediumWeapons();
    a.live.slots.current = k_small;
    WorldState world;
    world.tick = tickFromNanos(0);
    world.agents = {a};
    return world;
}

TEST(SlotPathSmokeTest, AnInterruptedDrawIsRecordedTurnedBackAndSurvivesASnapshot) {
    SlotWeapons const w = mediumWeapons();
    ASSERT_TRUE(validateLoadout(Loadout{SuitType::k_medium, w}));
    ASSERT_LT(k_gap_ticks * k_test_tick_ns * ns,
              slotSwitchDuration(SuitType::k_medium, w, InventorySlot::k_weapon_3))
        << "test setup: the second select lands inside the first draw";
    GameMap const map = flatFloor();
    WorldState world = start();
    WorldPresentation presentation;
    int ticks = 0;
    auto step = [&](std::optional<std::uint8_t> select) {
        WorldInput input;
        PlayerInputState in;
        in.controls.tick = tickFromNanos(static_cast<std::int64_t>(ticks + 1) * k_test_tick_ns);
        in.intents.select_slot = select;
        input.agent_inputs.push_back(in);
        WorldStepEvents events;
        WorldState const next = stepWorld(world, input, map, nullptr, &events);
        presentation = foldWorldPresentation(presentation, world, next, events);
        world = next;
        ++ticks;
    };
    for (int t = 0; t < k_settle_ticks; ++t) step(std::nullopt);
    step(k_medium);
    ASSERT_EQ(world.agents.at(0).live.slots.current, k_medium);
    for (int t = 1; t < k_gap_ticks; ++t) step(std::nullopt);
    step(k_side);
    ASSERT_EQ(world.agents.at(0).live.slots.current, k_side);

    SlotPath const record = presentationOf(presentation, k_id).slot_paths[k_medium];
    EXPECT_EQ(record.kind, SlotPathKind::k_draw);
    EXPECT_TRUE(record.reversed);

    WorldPresentation decoded;
    (void)deserializeWorldState(
        serializeWorldState(world, SnapshotSections::k_full | SnapshotSections::k_presentation,
                            &presentation),
        nullptr, &decoded);
    EXPECT_EQ(presentationOf(decoded, k_id).slot_paths,
              presentationOf(presentation, k_id).slot_paths);
}

}  // namespace
}  // namespace unbound
