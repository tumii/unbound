// step()'s buckler phases through stepWorld on the flat floor (physics_world.hpp): the passive
// drain from the commit on, the retract at an empty pool or a left-hand reload, a disc launcher
// firing under a raised buckler, and a two-agent smoke. The drain is read from bucklerDrainSince
// (game/buckler.hpp), every cost and cooldown from the tables, never a literal.
#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <set>
#include <vector>

#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/melee_table.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/buckler.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

using weapon::WeaponType;

constexpr auto k_melee = static_cast<std::size_t>(InventorySlot::k_melee);
constexpr auto k_side = static_cast<std::size_t>(InventorySlot::k_weapon_1);
NanosecondI64 const k_tick = k_physics_tick_ns * ns;
constexpr std::uint64_t k_wielder = 1;
constexpr std::uint64_t k_target = 2;
constexpr int k_hold_ticks = 300;

// Agent `id` of `suit` on team `team`, grounded at the origin: the buckler in the melee slot,
// `side` in slot 1 (current, magazine full), half its pool.
PlayerState agentOf(std::uint64_t id, suit::SuitType suit, WeaponType side, std::uint8_t team = 1) {
    PlayerState p;
    p.spawn.agent_id = id;
    p.spawn.suit_type = suit;
    p.spawn.team_id = team;
    p.spawn.loadout.weapons[k_melee] = WeaponType::k_buckler;
    p.spawn.loadout.weapons[k_side] = side;
    p.live.slots.magazine_rounds[k_side] = magazineRounds(side);
    p.live.slots.current = static_cast<std::uint8_t>(k_side);
    p.live.vitals.energy = suit::describe(suit).energy / 2;
    p.live.vitals.armor = suit::describe(suit).armor;
    p.live.body.grounded = true;
    return p;
}

struct Keys {
    bool melee_press = false;
    bool melee_held = false;
    bool fire = false;  // pressed and held
};

Keys raise() { return {true, true, false}; }
Keys hold() { return {false, true, false}; }
Keys holdAndFire() { return {false, true, true}; }

PlayerState const* findAgent(WorldState const& w, std::uint64_t id) {
    for (PlayerState const& p : w.agents)
        if (p.spawn.agent_id == id) return &p;
    return nullptr;
}

// One stepWorld tick, `keys` for the wielder, nothing for everybody else.
WorldState tickWith(WorldState const& w, Keys keys, GameMap const& map,
                    WorldStepEvents* events = nullptr) {
    WorldInput input;
    for (PlayerState const& p : w.agents) {
        PlayerInputState in;
        in.controls.tick = w.tick + k_tick;
        if (p.spawn.agent_id == k_wielder) {
            in.intents.melee_pressed = keys.melee_press;
            in.controls.melee_held = keys.melee_held;
            in.intents.fire_pressed = keys.fire;
            in.controls.fire_held = keys.fire;
        }
        input.agent_inputs.push_back(AgentInput(in));
    }
    WorldStepEvents local;
    return stepWorld(w, input, map, nullptr, events != nullptr ? events : &local);
}

WorldState worldOf(PlayerState const& p) {
    WorldState w;
    w.agents = {p};
    return w;
}

PlayerState wielder(WorldState const& w) {
    PlayerState const* p = findAgent(w, k_wielder);
    EXPECT_NE(p, nullptr);
    return p != nullptr ? *p : PlayerState{};
}

std::size_t projectilesOf(WorldState const& w, std::uint64_t owner) {
    return static_cast<std::size_t>(
        std::count_if(w.projectiles.begin(), w.projectiles.end(),
                      [owner](ProjectileState const& p) { return p.spawn.owner == owner; }));
}

// The smallest pool the buckler's gate passes with: positive and covering its cost.
std::int32_t bucklerMinEnergy() { return std::max(1, meleeOf(WeaponType::k_buckler).energy_cost); }

// --- The passive drain ---

TEST(BucklerStepTest, ThePoolFollowsTheDrainFromTheCommitTickOn) {
    GameMap const map = flatFloor();
    for (suit::SuitDescription const& row : suit::k_suits) {
        WorldState w = worldOf(agentOf(k_wielder, row.type, WeaponType::k_pistol));
        w = tickWith(w, raise(), map);
        ASSERT_TRUE(wielder(w).live.melee.deployed) << row.name;
        std::int32_t const at_commit = wielder(w).live.vitals.energy;
        ASSERT_GT(at_commit, game::bucklerDrainSince(k_hold_ticks * k_tick))
            << "test setup " << row.name;
        for (int n = 1; n <= k_hold_ticks; ++n) {
            w = tickWith(w, hold(), map);
            ASSERT_EQ(wielder(w).live.vitals.energy,
                      at_commit - game::bucklerDrainSince(n * k_tick))
                << row.name << " tick " << n;
            ASSERT_TRUE(wielder(w).live.melee.deployed) << row.name << " tick " << n;
        }
    }
}

TEST(BucklerStepTest, TheSameRunWithoutTheBucklerEndsAboveItsStart) {
    GameMap const map = flatFloor();
    for (suit::SuitDescription const& row : suit::k_suits) {
        WorldState w = worldOf(agentOf(k_wielder, row.type, WeaponType::k_pistol));
        std::int32_t const start = wielder(w).live.vitals.energy;
        for (int n = 0; n <= k_hold_ticks; ++n) w = tickWith(w, Keys{}, map);
        EXPECT_GT(wielder(w).live.vitals.energy, start) << row.name;
        EXPECT_FALSE(wielder(w).live.melee.deployed) << row.name;
    }
}

// --- The retract at an empty pool ---

TEST(BucklerStepTest, AnEmptyPoolRetractsItAndOnlyAFreshPressRaisesItAgain) {
    GameMap const map = flatFloor();
    for (suit::SuitDescription const& row : suit::k_suits) {
        PlayerState p = agentOf(k_wielder, row.type, WeaponType::k_pistol);
        p.live.vitals.energy = bucklerMinEnergy();
        WorldState w = worldOf(p);
        w = tickWith(w, raise(), map);
        ASSERT_TRUE(wielder(w).live.melee.deployed) << row.name;
        int ticks = 0;
        while (wielder(w).live.vitals.energy > 0) {
            ASSERT_TRUE(wielder(w).live.melee.deployed) << row.name << " tick " << ticks;
            ASSERT_LT(++ticks, 10'000) << row.name;
            w = tickWith(w, hold(), map);
        }
        EXPECT_FALSE(wielder(w).live.melee.deployed) << row.name << " on the empty tick";

        // Held on: never up again by itself, while the pool refills and the cooldown runs out.
        for (int i = 0; i < 10'000; ++i) {
            w = tickWith(w, hold(), map);
            PlayerState const s = wielder(w);
            ASSERT_FALSE(s.live.melee.deployed) << row.name << " held tick " << i;
            if (i >= 50 && s.live.vitals.energy >= bucklerMinEnergy() &&
                s.live.melee.cooldown_remaining <= k_tick)
                break;
        }
        ASSERT_GT(wielder(w).live.vitals.energy, 0) << row.name;
        w = tickWith(w, raise(), map);
        EXPECT_TRUE(wielder(w).live.melee.deployed) << row.name << " after a fresh press";
    }
}

// --- The retract at a left-hand reload ---

TEST(BucklerStepTest, APistolMagazineChangeRetractsItOnTheTickTheReloadStarts) {
    GameMap const map = flatFloor();
    for (suit::SuitDescription const& row : suit::k_suits) {
        WorldState w = worldOf(agentOf(k_wielder, row.type, WeaponType::k_pistol));
        w = tickWith(w, raise(), map);
        ASSERT_TRUE(wielder(w).live.melee.deployed) << row.name;
        bool reload_seen = false;
        bool fired = false;
        for (int i = 0; i < 2000 && !reload_seen; ++i) {
            std::uint8_t const rounds_before = wielder(w).live.slots.magazine_rounds[k_side];
            w = tickWith(w, holdAndFire(), map);
            PlayerState const s = wielder(w);
            fired = fired || s.live.slots.magazine_rounds[k_side] < rounds_before;
            if (s.live.slots.magazine_reload_remaining[k_side] > 0 * ns) {
                reload_seen = true;
                EXPECT_FALSE(s.live.melee.deployed) << row.name << " tick " << i;
            } else {
                ASSERT_TRUE(s.live.melee.deployed) << row.name << " tick " << i;
            }
        }
        EXPECT_TRUE(fired) << row.name << ": the pistol fired under the raised buckler";
        EXPECT_TRUE(reload_seen) << row.name;
    }
}

TEST(BucklerStepTest, OneShotgunShotRetractsItThatTick) {
    ASSERT_GT(weapon::describe(WeaponType::k_shotgun).cooldown, 0 * ns);
    GameMap const map = flatFloor();
    for (suit::SuitDescription const& row : suit::k_suits) {
        WorldState w = worldOf(agentOf(k_wielder, row.type, WeaponType::k_shotgun));
        w = tickWith(w, raise(), map);
        ASSERT_TRUE(wielder(w).live.melee.deployed) << row.name;
        w = tickWith(w, holdAndFire(), map);
        ASSERT_GT(projectilesOf(w, k_wielder), 0U) << row.name << ": the shotgun fired";
        EXPECT_FALSE(wielder(w).live.melee.deployed) << row.name;
    }
}

TEST(BucklerStepTest, ADiscLauncherFiresUnderTheRaisedBucklerAndItStaysUp) {
    GameMap const map = flatFloor();
    for (suit::SuitDescription const& row : suit::k_suits) {
        WorldState w = worldOf(agentOf(k_wielder, row.type, WeaponType::k_disc_launcher_s));
        w = tickWith(w, raise(), map);
        ASSERT_TRUE(wielder(w).live.melee.deployed) << row.name;
        ASSERT_EQ(projectilesOf(w, k_wielder), 0U) << row.name;
        w = tickWith(w, holdAndFire(), map);
        EXPECT_GT(projectilesOf(w, k_wielder), 0U) << row.name;
        EXPECT_TRUE(wielder(w).live.melee.deployed) << row.name;
    }
}

// --- Smoke: a raised buckler and a disc launcher against a target ---

struct Duel {
    std::vector<int> spawn_ticks;    // ticks on which a new disc of the wielder appeared
    std::vector<std::int32_t> pool;  // the wielder's pool after each tick
    std::vector<bool> up;            // the wielder's buckler after each tick
    std::int32_t target_damage = 0;  // the sum of the target's damage events
};

constexpr int k_duel_ticks = 200;  // 2 s

// A medium wielder at the origin facing yaw 0 with a disc launcher, a heavy on another team
// `ahead_mm` along +x. With `buckler` the wielder raises on the first tick and holds melee; it
// presses fire every tick.
Duel duel(bool buckler, std::int64_t ahead_mm) {
    GameMap const map = flatFloor();
    WorldState w;
    PlayerState const a =
        agentOf(k_wielder, suit::SuitType::k_medium, WeaponType::k_disc_launcher_m);
    PlayerState t = agentOf(k_target, suit::SuitType::k_heavy, WeaponType::k_pistol, 2);
    t.live.body.position.x = exactLengthFromMm(ahead_mm);
    t.live.body.prev_position = t.live.body.position;
    w.agents = {a, t};
    Duel out;
    std::set<std::uint64_t> seen;
    for (int i = 0; i < k_duel_ticks; ++i) {
        Keys const keys{buckler && i == 0, buckler, true};
        WorldStepEvents events;
        w = tickWith(w, keys, map, &events);
        for (DamageEvent const& e : events.damage)
            if (e.target_agent == k_target) out.target_damage += e.amount;
        bool spawned = false;
        for (ProjectileState const& p : w.projectiles) {
            if (p.spawn.owner == k_wielder && seen.insert(p.spawn.id).second) spawned = true;
        }
        if (spawned) out.spawn_ticks.push_back(i);
        PlayerState const* s = findAgent(w, k_wielder);
        if (s == nullptr) break;
        out.pool.push_back(s->live.vitals.energy);
        out.up.push_back(s->live.melee.deployed);
    }
    return out;
}

constexpr std::int64_t k_ahead_mm = 8000;

TEST(BucklerSmokeTest, DiscsFlyOnTheirCooldownThePoolOnlyFallsAndTheTargetIsHit) {
    Duel const raised = duel(true, k_ahead_mm);
    Duel const plain = duel(false, k_ahead_mm);
    ASSERT_GE(raised.spawn_ticks.size(), 2U);
    // The raised buckler does not change when the discs leave.
    EXPECT_EQ(raised.spawn_ticks, plain.spawn_ticks);
    for (std::size_t i = 1; i < raised.spawn_ticks.size(); ++i) {
        EXPECT_EQ(raised.spawn_ticks[i] - raised.spawn_ticks[i - 1],
                  raised.spawn_ticks[1] - raised.spawn_ticks[0])
            << i;
    }
    ASSERT_EQ(raised.pool.size(), static_cast<std::size_t>(k_duel_ticks));
    ASSERT_TRUE(raised.up[0]);
    for (std::size_t i = 1; i < raised.pool.size(); ++i) {
        EXPECT_LE(raised.pool[i], raised.pool[i - 1]) << i;
        if (raised.pool[i] > 0) EXPECT_TRUE(raised.up[i]) << i;
    }
    EXPECT_LT(raised.pool.back(), raised.pool.front());
    EXPECT_GT(raised.target_damage, 0);
}

}  // namespace
}  // namespace unbound
