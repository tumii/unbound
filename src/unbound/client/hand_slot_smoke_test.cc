/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Smoke test: the hand-slot record end to end through an in-process server and two predicting
// joiners fed its snapshots. A light with a small gun and the railgun in the arm slot switches gun
// -> arm slot; its own client and a second joiner both read the gun's slot as the hands' slot. And
// a server loadout grant that empties the recorded slot while a robot-carried slot is selected.

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/client/game_client.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/hand_slot.hpp"
#include "unbound/kinematics/presentation_fold.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

using suit::SuitType;
using weapon::WeaponType;

constexpr std::uint8_t k_gun_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
constexpr std::uint8_t k_arm_slot = static_cast<std::uint8_t>(InventorySlot::k_arm);
constexpr std::uint8_t k_large_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_4);
constexpr int k_gun_tick = 5;
constexpr int k_arm_tick = 60;
constexpr int k_ticks = 200;

PlayerState const* findAgent(WorldState const& w, std::uint64_t id) {
    for (PlayerState const& a : w.agents) {
        if (a.spawn.agent_id == id) return &a;
    }
    return nullptr;
}

/// An agent of `suit` on the floor at `x_mm` carrying `weapons`, its arm derived as at a spawn,
/// on its spawn slot.
PlayerState armed(double x_mm, SuitType suit, SlotWeapons const& weapons) {
    PlayerState a = makeAgent(x_mm, 0.0, 0, suit);
    a.live.body.grounded = true;
    a.spawn.loadout.weapons = weapons;
    a.spawn.arm_weapon = armWeapon(Loadout{suit, weapons});
    a.live.arm.item = armItemForWeapon(a.spawn.arm_weapon);
    a.live.arm.items_ready = armCapacity(suit, a.live.arm.item);
    a.live.slots.current = defaultSpawnSlot(weapons);
    return a;
}

PlayerInputState selecting(int t, std::optional<std::uint8_t> slot) {
    PlayerInputState in;
    in.controls.tick = tickFromNanos(static_cast<std::int64_t>(t) * k_test_tick_ns);
    in.intents.select_slot = slot;
    return in;
}

TEST(HandSlotSmoke, BothJoinersSeeTheGunInHandWhileTheRailgunIsSelected) {
    GameMap const map = flatFloor();
    GameServer server(map, Slice{}, 256);
    SlotWeapons rail_light{};
    rail_light.fill(WeaponType::k_none);
    rail_light[static_cast<std::size_t>(InventorySlot::k_melee)] = WeaponType::k_sword;
    rail_light[k_gun_slot] = WeaponType::k_chaingun_s;
    rail_light[k_arm_slot] = WeaponType::k_railgun;
    ASSERT_TRUE(validateLoadout(Loadout{SuitType::k_light, rail_light}));
    std::uint64_t const shooter = server.addAgent(armed(-2000.0, SuitType::k_light, rail_light));
    std::uint64_t const watcher = server.addAgent(
        armed(2000.0, SuitType::k_light, defaultLoadout(SuitType::k_light).weapons));
    GameClient shooter_client(map, shooter, server.state(), 256);
    GameClient watcher_client(map, watcher, server.state(), 256);

    for (int t = 1; t <= k_ticks; ++t) {
        std::optional<std::uint8_t> select;
        if (t == k_gun_tick) select = k_gun_slot;
        if (t == k_arm_tick) select = k_arm_slot;
        PlayerInputState const in = selecting(t, select);
        (void)shooter_client.predict(in);
        (void)watcher_client.predict(selecting(t, std::nullopt));
        server.setInput(shooter, in);
        server.tick();
        std::vector<std::byte> const bytes = server.snapshot();
        shooter_client.applySnapshot(deserializeWorldState(bytes));
        watcher_client.applySnapshot(deserializeWorldState(bytes));
    }

    PlayerState const* on_server = findAgent(server.state(), shooter);
    ASSERT_NE(on_server, nullptr);
    ASSERT_EQ(on_server->live.slots.current, k_arm_slot) << "test setup: the railgun is selected";

    PlayerState const* own = findAgent(shooter_client.state(), shooter);
    ASSERT_NE(own, nullptr);
    ASSERT_EQ(own->live.slots.current, k_arm_slot);
    EXPECT_EQ(heldHandSlot(*own, presentationOf(shooter_client.presentation(), shooter)),
              k_gun_slot);

    PlayerState const* remote = findAgent(watcher_client.state(), shooter);
    ASSERT_NE(remote, nullptr);
    ASSERT_EQ(remote->live.slots.current, k_arm_slot);
    EXPECT_EQ(heldHandSlot(*remote, presentationOf(watcher_client.presentation(), shooter)),
              k_gun_slot);
}

TEST(HandSlotSmoke, ALoadoutGrantThatEmptiesTheRecordedSlotFallsBack) {
    GameMap const map = flatFloor();
    GameServer server(map, Slice{}, 256);
    SlotWeapons heavy = defaultLoadout(SuitType::k_heavy).weapons;
    heavy[k_gun_slot] = WeaponType::k_chaingun_s;
    heavy[k_large_slot] = WeaponType::k_chaingun_l;
    ASSERT_TRUE(validateLoadout(Loadout{SuitType::k_heavy, heavy}));
    ASSERT_TRUE(robotCarried(SuitType::k_heavy, heavy, InventorySlot::k_weapon_4));
    std::uint64_t const id = server.addAgent(armed(0.0, SuitType::k_heavy, heavy));

    auto const run = [&](int from, int to, std::optional<std::uint8_t> slot) {
        for (int t = from; t < to; ++t) {
            server.setInput(id, selecting(t, t == from ? slot : std::nullopt));
            server.tick();
        }
    };
    run(1, 60, k_gun_slot);
    run(60, 120, k_large_slot);
    PlayerState const* agent = findAgent(server.state(), id);
    ASSERT_NE(agent, nullptr);
    ASSERT_EQ(agent->live.slots.current, k_large_slot) << "test setup: X -> R";
    ASSERT_EQ(heldHandSlot(*agent, presentationOf(server.presentation(), id)), k_gun_slot)
        << "test setup: the hands keep the small gun";

    SlotWeapons granted = heavy;
    granted[k_gun_slot] = WeaponType::k_none;
    ASSERT_TRUE(validateLoadout(Loadout{SuitType::k_heavy, granted}));
    ASSERT_TRUE(server.setAgentWeapons(id, granted, k_large_slot));
    run(120, 160, std::nullopt);

    agent = findAgent(server.state(), id);
    ASSERT_NE(agent, nullptr);
    ASSERT_EQ(agent->live.slots.current, k_large_slot);
    std::uint8_t const held = heldHandSlot(*agent, presentationOf(server.presentation(), id));
    EXPECT_EQ(held, fallbackHandSlot(SuitType::k_heavy, granted));
    EXPECT_NE(held, k_gun_slot);
}

}  // namespace
}  // namespace unbound
