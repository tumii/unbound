/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The revolver through stepWorld on a light suit: a press on every tick fires at the row's
// cooldown, empties the magazine, waits out the reload and fires again; a held trigger after one
// press fires once. Every duration is read from the weapon's own rows.

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"

namespace unbound {
namespace {

using weapon::WeaponType;

constexpr std::size_t k_gun_slot = static_cast<std::size_t>(InventorySlot::k_weapon_1);
constexpr int k_two_seconds = static_cast<int>(2'000'000'000 / k_test_tick_ns);

int ticksOf(NanosecondI64 d) { return static_cast<int>(toNanos(d) / k_test_tick_ns); }

// A light suit high above the flat map with a full revolver current in its side-arm slot.
class Range {
   public:
    Range() : m_map(makeFlatMap()) {
        PlayerState agent = makeAgent(0.0, 5000.0, 1, suit::SuitType::k_light);
        agent.spawn.loadout.weapons[k_gun_slot] = WeaponType::k_revolver;
        agent.live.slots.magazine_rounds[k_gun_slot] =
            static_cast<std::uint8_t>(magazineRounds(WeaponType::k_revolver));
        agent.live.slots.current = static_cast<std::uint8_t>(k_gun_slot);
        m_world.agents.push_back(agent);
    }

    // Steps one tick; returns the number of fire events.
    std::size_t step(bool pressed, bool held) {
        ++m_t;
        PlayerInputState in;
        in.controls.tick = tickFromNanos(static_cast<std::int64_t>(m_t) * k_test_tick_ns);
        in.controls.fire_held = held;
        in.intents.fire_pressed = pressed;
        in.controls.aim_target = Vec3Point<ExactLength>{0 * mm, 500 * mm, 0 * mm};
        WorldInput input;
        input.agent_inputs.push_back(in);
        WorldStepEvents events;
        m_world = stepWorld(m_world, input, m_map, nullptr, &events);
        return events.fires.size();
    }

   private:
    GameMap m_map;
    WorldState m_world;
    int m_t = 0;
};

TEST(RevolverSmokeTest, APressEveryTickFiresAtTheCooldownEmptiesTheMagazineAndWaitsTheReload) {
    WeaponType const gun = WeaponType::k_revolver;
    int const rounds = magazineRounds(gun);
    int const cooldown = ticksOf(weapon::describe(gun).cooldown);
    int const reload = ticksOf(magazineReload(gun));
    ASSERT_GT(rounds, 1);
    ASSERT_GT(cooldown, 0);
    // Long enough for a whole magazine, its reload and the next round, and at least 2 s.
    int const run = std::max(k_two_seconds, (rounds + 1) * cooldown + reload + 2);

    Range range;
    std::vector<int> fire_ticks;
    for (int t = 0; t < run; ++t) {
        std::size_t const fires = range.step(true, true);
        ASSERT_LE(fires, 1u) << "tick " << t;
        if (fires == 1) fire_ticks.push_back(t);
    }

    ASSERT_GT(static_cast<int>(fire_ticks.size()), rounds) << "fires again after the reload";
    for (int i = 1; i < rounds; ++i) {
        EXPECT_EQ(fire_ticks[i] - fire_ticks[i - 1], cooldown) << "round " << i;
    }
    int const after_reload = fire_ticks[rounds] - fire_ticks[rounds - 1];
    EXPECT_GE(after_reload, reload - 1) << "the reload follows the magazine's last round";
    EXPECT_GT(after_reload, cooldown) << "the magazine ran dry after its rounds";
}

TEST(RevolverSmokeTest, OnePressThenAHeldTriggerFiresExactlyOneRound) {
    Range range;
    std::size_t fires = range.step(true, true);
    for (int t = 1; t < k_two_seconds; ++t) fires += range.step(false, true);
    EXPECT_EQ(fires, 1u);
}

}  // namespace
}  // namespace unbound
