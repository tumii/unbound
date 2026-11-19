// Smoke: a raised buckler against a disc launcher through stepWorld on the flat floor, the way the
// app steps the world. Agent A holds the buckler (or a sword for the reference run), agent B 10 m
// away fires one disc at A. The hitpoints a shot removes are read from the sword run, the energy
// they cost from game/buckler.hpp's factor; no weapon's damage number is written here.
#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <numbers>
#include <vector>

#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/buckler.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

using weapon::WeaponType;

constexpr auto k_melee = static_cast<std::size_t>(InventorySlot::k_melee);
constexpr auto k_side = static_cast<std::size_t>(InventorySlot::k_weapon_1);
NanosecondI64 const k_tick = k_physics_tick_ns * ns;
constexpr std::uint64_t k_a = 1;
constexpr std::uint64_t k_b = 2;
constexpr std::int64_t k_apart_mm = 10'000;
constexpr int k_raise_tick = 5;                     // T
constexpr int k_fire_tick = k_raise_tick + 30 + 1;  // after T + 300 ms
constexpr int k_ticks = 300;

std::uint16_t const k_yaw_plus_x = yawToQuantum(0.0);
std::uint16_t const k_yaw_minus_x = yawToQuantum(std::numbers::pi);

struct Scenario {
    WeaponType a_melee = WeaponType::k_buckler;
    bool b_fires = true;
    bool a_faces_b = true;
    WeaponType b_weapon = WeaponType::k_disc_launcher_s;
    std::int64_t apart_mm = k_apart_mm;
    double b_pitch_rad = 0.0;
};

struct Trace {
    std::vector<std::int32_t> energy, shield, armor;
    std::vector<bool> up;
    std::int32_t removed_from_a = 0;  // the sum of A's damage events
};

PlayerState agentOf(std::uint64_t id, WeaponType melee, WeaponType side, std::uint8_t team,
                    std::int64_t x_mm) {
    PlayerState p;
    p.spawn.agent_id = id;
    p.spawn.suit_type = suit::SuitType::k_heavy;
    p.spawn.team_id = team;
    p.spawn.loadout.weapons[k_melee] = melee;
    p.spawn.loadout.weapons[k_side] = side;
    p.live.slots.magazine_rounds[k_side] = magazineRounds(side);
    p.live.slots.current = static_cast<std::uint8_t>(k_side);
    p.live.vitals.energy = suit::describe(p.spawn.suit_type).energy;
    p.live.vitals.armor = suit::describe(p.spawn.suit_type).armor;
    p.live.body.grounded = true;
    p.live.body.position.x = exactLengthFromMm(x_mm);
    p.live.body.prev_position = p.live.body.position;
    return p;
}

PlayerState const* findAgent(WorldState const& w, std::uint64_t id) {
    for (PlayerState const& p : w.agents)
        if (p.spawn.agent_id == id) return &p;
    return nullptr;
}

Trace runOf(Scenario const& r) {
    GameMap const map = flatFloor();
    WorldState w;
    w.agents = {agentOf(k_a, r.a_melee, WeaponType::k_pistol, 1, 0),
                agentOf(k_b, WeaponType::k_sword, r.b_weapon, 2, r.apart_mm)};
    Trace t;
    for (int i = 0; i < k_ticks; ++i) {
        WorldInput input;
        for (PlayerState const& p : w.agents) {
            PlayerInputState in;
            in.controls.tick = w.tick + k_tick;
            if (p.spawn.agent_id == k_a) {
                in.controls.view_yaw = r.a_faces_b ? k_yaw_plus_x : k_yaw_minus_x;
                in.intents.melee_pressed = i == k_raise_tick;
                in.controls.melee_held = i >= k_raise_tick;
            } else {
                in.controls.view_yaw = k_yaw_minus_x;
                in.controls.view_pitch = pitchToQuantum(r.b_pitch_rad);
                bool const fire = r.b_fires && i == k_fire_tick;
                in.intents.fire_pressed = fire;
                in.controls.fire_held = fire;
            }
            input.agent_inputs.push_back(AgentInput(in));
        }
        WorldStepEvents events;
        w = stepWorld(w, input, map, nullptr, &events);
        for (DamageEvent const& e : events.damage)
            if (e.target_agent == k_a) t.removed_from_a += e.amount;
        PlayerState const* a = findAgent(w, k_a);
        if (a == nullptr) break;
        t.energy.push_back(a->live.vitals.energy);
        t.shield.push_back(a->live.vitals.shield);
        t.armor.push_back(a->live.vitals.armor);
        t.up.push_back(a->live.melee.deployed);
    }
    return t;
}

// B aims the disc at the floor short of A: a whole disc on the body breaks a full shield, so the
// splash alone is what keeps run 2's shield standing (no armour reduction hides the demand).
constexpr double k_disc_pitch_rad = -0.3;

TEST(BucklerBlockSmokeTest, AFacingBucklerPaysTwiceTheHitpointsTheSwordRunLosesInEnergy) {
    Trace const run0 = runOf(
        {.a_melee = WeaponType::k_buckler, .b_fires = false, .b_pitch_rad = k_disc_pitch_rad});
    Trace const run1 = runOf({.a_melee = WeaponType::k_buckler, .b_pitch_rad = k_disc_pitch_rad});
    Trace const run2 = runOf({.a_melee = WeaponType::k_sword, .b_pitch_rad = k_disc_pitch_rad});
    Trace const run3 = runOf(
        {.a_melee = WeaponType::k_buckler, .a_faces_b = false, .b_pitch_rad = k_disc_pitch_rad});
    ASSERT_EQ(run0.energy.size(), static_cast<std::size_t>(k_ticks));
    ASSERT_EQ(run1.energy.size(), static_cast<std::size_t>(k_ticks));
    ASSERT_EQ(run2.energy.size(), static_cast<std::size_t>(k_ticks));
    ASSERT_EQ(run3.energy.size(), static_cast<std::size_t>(k_ticks));

    // Scenario 2 sets the scale: the disc hits A and leaves the shield standing (no armour
    // reduction).
    std::int32_t const removed = run2.removed_from_a;
    ASSERT_GT(removed, 0) << "B's disc hits A";
    ASSERT_GT(run2.shield.back(), 0) << "test setup: the shield must survive the disc";
    ASSERT_EQ(run2.armor.back(), run2.armor.front());
    EXPECT_EQ(run2.shield.front() - run2.shield.back(), removed);

    // Scenario 1: shield and armour as in run 0 every tick, the pool lower by the factor times
    // that.
    ASSERT_TRUE(run0.up.back()) << "the buckler is still up at the end of run 0";
    for (int i = 0; i < k_ticks; ++i) {
        EXPECT_EQ(run1.shield[i], run0.shield[i]) << "tick " << i;
        EXPECT_EQ(run1.armor[i], run0.armor[i]) << "tick " << i;
    }
    EXPECT_EQ(run1.removed_from_a, 0) << "a fully absorbed hit raises no DamageEvent";
    EXPECT_TRUE(run1.up.back()) << "a pool this large does not break";
    EXPECT_EQ(run0.energy.back() - run1.energy.back(), removed * k_buckler_energy_per_hitpoint);
    int impact = -1;
    for (int i = 0; i < k_ticks && impact < 0; ++i)
        if (run1.energy[i] != run0.energy[i]) impact = i;
    ASSERT_GT(impact, k_fire_tick);
    for (int i = impact; i < k_ticks; ++i) EXPECT_LT(run1.energy[i], run0.energy[i]) << i;

    // Scenario 3: turned away, the shield takes what it takes in the sword run; the pool is run
    // 0's.
    EXPECT_EQ(run3.shield.front() - run3.shield.back(), removed);
    EXPECT_EQ(run3.removed_from_a, removed);
    EXPECT_EQ(run3.energy.back(), run0.energy.back());
}

// A pistol round is a direct hit with no splash: the same comparison on the direct-hit path alone.
TEST(BucklerBlockSmokeTest, APistolDirectHitFacingIsPaidInEnergyAndAwayReachesTheShield) {
    Scenario const base{.b_weapon = WeaponType::k_pistol, .apart_mm = k_apart_mm / 4};
    auto const pistol_run = [&base](Scenario r) {
        r.b_weapon = base.b_weapon;
        r.apart_mm = base.apart_mm;
        return runOf(r);
    };
    Trace const quiet = pistol_run({.b_fires = false});
    Trace const facing = pistol_run({});
    Trace const sword = pistol_run({.a_melee = WeaponType::k_sword});
    Trace const away = pistol_run({.a_faces_b = false});
    ASSERT_GT(sword.removed_from_a, 0) << "B's pistol round hits A";
    ASSERT_GT(sword.shield.back(), 0) << "test setup";
    EXPECT_EQ(facing.shield.back(), quiet.shield.back());
    EXPECT_EQ(facing.armor.back(), quiet.armor.back());
    EXPECT_EQ(facing.removed_from_a, 0);
    EXPECT_GT(quiet.energy.back(), facing.energy.back())
        << "the round meets the dome's cap, whose normal sets the hit, and is paid in energy";
    EXPECT_EQ(away.removed_from_a, sword.removed_from_a);
    EXPECT_EQ(away.shield.back(), sword.shield.back());
    EXPECT_EQ(away.energy.back(), quiet.energy.back());
}

}  // namespace
}  // namespace unbound
