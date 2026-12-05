/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The impaler XS through stepWorld: one bolt per press, the magazine's reload on and off hand,
// and the two bolts' behavior at a surface. Every duration is read from the weapon's own rows.

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <cstdlib>

#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "unbound/common/extension.hpp"
#include "unbound/common/weapon/fuse.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"

namespace unbound {
namespace {

using weapon::WeaponType;

constexpr std::size_t k_gun_slot = static_cast<std::size_t>(InventorySlot::k_weapon_1);
constexpr std::size_t k_other_slot = static_cast<std::size_t>(InventorySlot::k_weapon_2);

int ticksOf(NanosecondI64 d) { return static_cast<int>(toNanos(d) / k_test_tick_ns); }

// One agent `height_mm` above the flat map with the loaded gun in hand, stepped tick by tick.
class Range {
   public:
    Range(WeaponType gun, double height_mm) : m_map(makeFlatMap()) {
        PlayerState agent = makeAgent(0.0, height_mm, 1);
        agent.spawn.loadout.weapons[k_gun_slot] = gun;
        agent.live.slots.magazine_rounds[k_gun_slot] = 1;
        agent.live.slots.current = static_cast<std::uint8_t>(k_gun_slot);
        m_world.agents.push_back(agent);
    }

    WorldStepEvents step(bool pressed, bool held) {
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
        return events;
    }

    std::size_t idle(int ticks) {
        std::size_t fires = 0;
        for (int i = 0; i < ticks; ++i) fires += step(false, false).fires.size();
        return fires;
    }

    WorldState& world() { return m_world; }
    AgentSlots const& slots() const { return m_world.agents.front().live.slots; }

   private:
    GameMap m_map;
    WorldState m_world;
    int m_t = 0;
};

TEST(ImpalerXsFireTest, HoldingTheTriggerAcrossTwoReloadsFiresOnce) {
    for (WeaponType const gun : {WeaponType::k_impaler_xs, WeaponType::k_imploder_xs}) {
        Range range(gun, 5000.0);
        std::size_t fires = range.step(true, true).fires.size();
        for (int i = 0; i < 2 * ticksOf(magazineReload(gun)); ++i) {
            fires += range.step(false, true).fires.size();
        }
        EXPECT_EQ(fires, 1u) << weapon::name(gun);
    }
}

TEST(ImpalerXsFireTest, APressDuringTheReloadFiresNothingAndOneAfterItFiresAgain) {
    WeaponType const gun = WeaponType::k_impaler_xs;
    int const reload = ticksOf(magazineReload(gun));
    Range range(gun, 5000.0);
    ASSERT_EQ(range.step(true, true).fires.size(), 1u);
    range.step(false, false);
    range.idle(reload / 2);
    EXPECT_EQ(range.step(true, true).fires.size(), 0u);
    EXPECT_EQ(range.idle(reload), 0u);
    EXPECT_EQ(range.slots().magazine_rounds[k_gun_slot], 1);
    EXPECT_EQ(range.step(true, true).fires.size(), 1u);
}

TEST(ImpalerXsFireTest, AnOffHandSpentSlotRefillsInTwiceTheReload) {
    WeaponType const gun = WeaponType::k_impaler_xs;
    int const reload = ticksOf(magazineReload(gun));
    Range range(gun, 5000.0);
    PlayerState& agent = range.world().agents.front();
    agent.spawn.loadout.weapons[k_other_slot] = WeaponType::k_chaingun_s;
    agent.live.slots.current = static_cast<std::uint8_t>(k_other_slot);
    agent.live.slots.magazine_rounds[k_gun_slot] = 0;

    range.idle(2 * reload - 2);
    EXPECT_EQ(range.slots().magazine_rounds[k_gun_slot], 0);
    range.idle(4);
    EXPECT_EQ(range.slots().magazine_rounds[k_gun_slot], 1);
}

TEST(ImpalerXsBoltTest, TheExTipBoltSticksAndBlastsAfterItsFuse) {
    WeaponType const gun = WeaponType::k_imploder_xs;
    Range range(gun, 1500.0);
    range.step(true, true);
    int stuck_at = -1;
    int blast_at = -1;
    for (int t = 0; t < 500 && blast_at < 0; ++t) {
        WorldStepEvents const events = range.step(false, false);
        if (stuck_at < 0) {
            for (ProjectileState const& p : range.world().projectiles) {
                if (p.live.motion == ProjectileMotion::k_stuck) stuck_at = t;
            }
        }
        if (!events.explosions.empty()) {
            blast_at = t;
            EXPECT_EQ(events.explosions.front().weapon, gun);
        }
    }
    ASSERT_GE(stuck_at, 0);
    ASSERT_GE(blast_at, 0);
    int const fuse = ticksOf(extension<weapon::Fuse>(gun)->fuse_after_impact);
    EXPECT_LE(std::abs(blast_at - stuck_at - fuse), 2);
}

TEST(ImpalerXsBoltTest, ThePlainBoltVanishesOnContactWithoutABlast) {
    Range range(WeaponType::k_impaler_xs, 1500.0);
    range.step(true, true);
    bool spawned = !range.world().projectiles.empty();
    std::size_t explosions = 0;
    for (int t = 0; t < 100; ++t) {
        explosions += range.step(false, false).explosions.size();
        spawned = spawned || !range.world().projectiles.empty();
    }
    EXPECT_TRUE(spawned);
    EXPECT_TRUE(range.world().projectiles.empty());
    EXPECT_EQ(explosions, 0u);
}

}  // namespace
}  // namespace unbound
