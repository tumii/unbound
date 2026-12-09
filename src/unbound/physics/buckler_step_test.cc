/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// step()'s buckler phases through stepWorld on the flat floor (physics_world.hpp): the passive
// drain from the commit on, the retract at an empty pool or a left-hand reload, a disc launcher
// firing under a raised buckler, and a two-agent smoke. The drain is read from bucklerDrainSince
// (game/buckler.hpp), every cost and cooldown from the tables, never a literal.
#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <set>
#include <string_view>
#include <vector>

#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/melee_table.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/buckler.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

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
    bool reload = false;
    bool throw_key = false;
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
            in.intents.reload_pressed = keys.reload;
            in.intents.throw_held = keys.throw_key;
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

// One stepWorld tick applying `actions` for the wielder with the deploy key held.
WorldState applyHeld(WorldState const& w, std::vector<AgentAction> actions, GameMap const& map,
                     WorldStepEvents* events) {
    PlayerControls controls;
    controls.tick = w.tick + k_tick;
    controls.melee_held = true;
    WorldInput input;
    input.agent_inputs.push_back(AgentInput(controls, std::move(actions)));
    return stepWorld(w, input, map, nullptr, events);
}

TEST(BucklerStepTest, ALateDeployIsChargedFromTheApplyingTickOnNeverForTheLagTicks) {
    constexpr int k_lag_ticks = 3;
    constexpr int k_settle_ticks = 10;
    NanosecondI64 const lag = k_lag_ticks * k_tick;
    GameMap const map = flatFloor();
    for (suit::SuitDescription const& row : suit::k_suits) {
        WorldState w = worldOf(agentOf(k_wielder, row.type, WeaponType::k_pistol));
        for (int i = 0; i < k_settle_ticks; ++i) w = tickWith(w, Keys{}, map);
        TickPoint const now = w.tick + k_tick;

        WorldStepEvents baseline_events;
        WorldState const baseline = applyHeld(w, {}, map, &baseline_events);

        AgentAction deploy;
        deploy.kind = ActionKind::k_melee_swing;
        deploy.tick = now - lag;
        deploy.seq = 1;
        deploy.basis.origin = wielder(w).live.body.position;
        WorldStepEvents events;
        WorldState late = applyHeld(w, {deploy}, map, &events);
        ASSERT_TRUE(events.rejected_actions.empty()) << row.name;
        PlayerState const applied = wielder(late);
        ASSERT_TRUE(applied.live.melee.deployed) << row.name;
        ASSERT_TRUE(applied.live.melee.deployed_at.has_value()) << row.name;
        EXPECT_EQ(*applied.live.melee.deployed_at, deploy.tick) << row.name;

        std::int64_t const first_tick_drain =
            game::bucklerDrainSince(lag) - game::bucklerDrainSince(lag - k_tick);
        EXPECT_EQ(applied.live.vitals.energy, wielder(baseline).live.vitals.energy -
                                                  meleeOf(WeaponType::k_buckler).energy_cost -
                                                  first_tick_drain)
            << row.name;

        late = tickWith(late, hold(), map);
        ASSERT_TRUE(wielder(late).live.melee.deployed) << row.name;
        EXPECT_EQ(wielder(late).live.vitals.energy,
                  applied.live.vitals.energy -
                      (game::bucklerDrainSince(lag + k_tick) - game::bucklerDrainSince(lag)))
            << row.name;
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
        PlayerState a = agentOf(k_wielder, row.type, WeaponType::k_pistol);
        ASSERT_GT(a.live.slots.magazine_rounds[k_side], 0U) << row.name;
        --a.live.slots.magazine_rounds[k_side];
        WorldState w = worldOf(a);
        w = tickWith(w, raise(), map);
        ASSERT_TRUE(wielder(w).live.melee.deployed) << row.name;
        ASSERT_EQ(wielder(w).live.slots.magazine_reload_remaining[k_side], 0 * ns) << row.name;
        w = tickWith(w, Keys{false, true, false, true}, map);
        PlayerState const s = wielder(w);
        ASSERT_GT(s.live.slots.magazine_reload_remaining[k_side], 0 * ns) << row.name;
        EXPECT_EQ(s.live.slots.magazine_rounds[k_side], a.live.slots.magazine_rounds[k_side])
            << row.name << ": no round fired";
        EXPECT_FALSE(s.live.melee.deployed) << row.name;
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

TEST(BucklerStepTest, ADiscLauncherFiresUnderTheRaisedBucklerAndItDrops) {
    GameMap const map = flatFloor();
    for (suit::SuitDescription const& row : suit::k_suits) {
        WorldState w = worldOf(agentOf(k_wielder, row.type, WeaponType::k_disc_launcher_s));
        w = tickWith(w, raise(), map);
        ASSERT_TRUE(wielder(w).live.melee.deployed) << row.name;
        ASSERT_EQ(projectilesOf(w, k_wielder), 0U) << row.name;
        w = tickWith(w, holdAndFire(), map);
        EXPECT_GT(projectilesOf(w, k_wielder), 0U) << row.name;
        EXPECT_FALSE(wielder(w).live.melee.deployed) << row.name;
        EXPECT_EQ(wielder(w).live.melee.cooldown_remaining, meleeCooldown(WeaponType::k_buckler))
            << row.name;
    }
}

// --- The drop on a shot, a throw or a grapple cast (bucklerAfterShot through step()) ---

constexpr auto k_arm = static_cast<std::size_t>(InventorySlot::k_arm);
NanosecondI64 const k_buckler_cooldown = meleeCooldown(WeaponType::k_buckler);
// Ticks from a drop to the earliest fresh press that raises it again (melee_step.hpp).
int const k_reraise_ticks = static_cast<int>(k_buckler_cooldown / k_tick);

Keys raiseAndFire() { return {true, true, true}; }
Keys holdAndThrow() { return {false, true, false, false, true}; }

bool performed(WorldStepEvents const& events, ActionKind kind) {
    return std::any_of(events.actions.begin(), events.actions.end(),
                       [kind](AgentActionRecord const& r) {
                           return r.agent_id == k_wielder && r.action.kind == kind;
                       });
}

// agentOf with `arm` in the arm slot, its item in hand and a full pouch.
PlayerState armedAgent(suit::SuitType suit, WeaponType side, WeaponType arm) {
    PlayerState p = agentOf(k_wielder, suit, side);
    p.spawn.loadout.weapons[k_arm] = arm;
    p.spawn.arm_weapon = arm;
    p.live.arm.item = armItemForWeapon(arm);
    p.live.arm.items_ready = armCapacity(suit, p.live.arm.item);
    return p;
}

// Raises on one tick, then holds melee and fire until the first k_fire; returns that tick's world.
// The buckler must stay up on every tick before the shot.
WorldState raiseThenFireUntilTheFirstShot(WorldState w, GameMap const& map, std::string_view name) {
    w = tickWith(w, raise(), map);
    EXPECT_TRUE(wielder(w).live.melee.deployed) << name;
    for (int i = 0; i < 1000; ++i) {
        WorldStepEvents events;
        w = tickWith(w, holdAndFire(), map, &events);
        if (performed(events, ActionKind::k_fire)) return w;
        EXPECT_TRUE(wielder(w).live.melee.deployed)
            << name << " before the first round, tick " << i;
    }
    ADD_FAILURE() << name << ": never fired";
    return w;
}

TEST(BucklerShotDropTest, AHeldChaingunDropsItOnTheTickItsFirstRoundLeaves) {
    GameMap const map = flatFloor();
    for (suit::SuitDescription const& row : suit::k_suits) {
        WorldState w = worldOf(agentOf(k_wielder, row.type, WeaponType::k_chaingun_s));
        w = raiseThenFireUntilTheFirstShot(w, map, row.name);
        EXPECT_GT(projectilesOf(w, k_wielder), 0U) << row.name;
        EXPECT_FALSE(wielder(w).live.melee.deployed) << row.name;
        EXPECT_QUANTITY_EQ(wielder(w).live.melee.cooldown_remaining, k_buckler_cooldown);
    }
}

TEST(BucklerShotDropTest, APistolDropsItOnTheFirstShotBeforeAnyMagazineChange) {
    GameMap const map = flatFloor();
    for (suit::SuitDescription const& row : suit::k_suits) {
        WorldState w = worldOf(agentOf(k_wielder, row.type, WeaponType::k_pistol));
        w = raiseThenFireUntilTheFirstShot(w, map, row.name);
        PlayerState const s = wielder(w);
        EXPECT_LT(s.live.slots.magazine_rounds[k_side], magazineRounds(WeaponType::k_pistol))
            << row.name;
        EXPECT_EQ(s.live.slots.magazine_reload_remaining[k_side], 0 * ns) << row.name;
        EXPECT_FALSE(s.live.melee.deployed) << row.name;
        EXPECT_QUANTITY_EQ(s.live.melee.cooldown_remaining, k_buckler_cooldown);
    }
}

TEST(BucklerShotDropTest, AShotFromTheArmWeaponSlotDropsIt) {
    WeaponType const arm = WeaponType::k_chaingun_s;
    ASSERT_TRUE(fitsArmSlot(arm));
    ASSERT_EQ(armItemForWeapon(arm), ArmItem::k_weapon);
    GameMap const map = flatFloor();
    for (suit::SuitDescription const& row : suit::k_suits) {
        PlayerState p = armedAgent(row.type, WeaponType::k_shotgun, arm);
        p.live.slots.current = static_cast<std::uint8_t>(k_arm);
        p.live.slots.magazine_rounds[k_arm] = magazineRounds(arm);
        WorldState w = worldOf(p);
        w = raiseThenFireUntilTheFirstShot(w, map, row.name);
        EXPECT_FALSE(wielder(w).live.melee.deployed) << row.name;
        EXPECT_QUANTITY_EQ(wielder(w).live.melee.cooldown_remaining, k_buckler_cooldown);
    }
}

// Raises, then holds melee throughout and the throw key until the charge is spun up (then lets go)
// until `release` is performed: the buckler stays up on every earlier tick, the commit tick
// included, and is down on the release tick.
void expectTheReleaseTickDropsIt(WeaponType arm, ActionKind release) {
    GameMap const map = flatFloor();
    for (suit::SuitDescription const& row : suit::k_suits) {
        WorldState w = worldOf(armedAgent(row.type, WeaponType::k_shotgun, arm));
        w = tickWith(w, raise(), map);
        ASSERT_TRUE(wielder(w).live.melee.deployed) << row.name;
        bool committed = false;
        bool released = false;
        for (int i = 0; i < 1000 && !released; ++i) {
            WorldStepEvents events;
            bool const spun_up =
                wielder(w).live.arm.charge_ns >= armSpinupNs(armItemForWeapon(arm));
            w = tickWith(w, spun_up ? hold() : holdAndThrow(), map, &events);
            committed = committed || performed(events, ActionKind::k_arm_commit);
            released = performed(events, release);
            if (!released) ASSERT_TRUE(wielder(w).live.melee.deployed) << row.name << " tick " << i;
        }
        ASSERT_TRUE(committed) << row.name;
        ASSERT_TRUE(released) << row.name;
        EXPECT_FALSE(wielder(w).live.melee.deployed) << row.name;
        EXPECT_QUANTITY_EQ(wielder(w).live.melee.cooldown_remaining, k_buckler_cooldown);
    }
}

TEST(BucklerShotDropTest, AGrenadeDropsItOnTheReleaseTickNotOnTheCommitTick) {
    ASSERT_EQ(armItemForWeapon(weapon::k_default_arm_throw), ArmItem::k_grenade);
    expectTheReleaseTickDropsIt(weapon::k_default_arm_throw, ActionKind::k_arm_throw);
}

TEST(BucklerShotDropTest, AGrappleCastDropsIt) {
    expectTheReleaseTickDropsIt(WeaponType::k_grapple, ActionKind::k_grapple_cast);
}

TEST(BucklerShotDropTest, RaisingAndFiringOnTheSameTickLeavesItDown) {
    GameMap const map = flatFloor();
    for (suit::SuitDescription const& row : suit::k_suits) {
        WorldState w = worldOf(agentOf(k_wielder, row.type, WeaponType::k_disc_launcher_s));
        WorldStepEvents events;
        w = tickWith(w, raiseAndFire(), map, &events);
        ASSERT_TRUE(performed(events, ActionKind::k_fire)) << row.name;
        EXPECT_FALSE(wielder(w).live.melee.deployed) << row.name;
        EXPECT_QUANTITY_EQ(wielder(w).live.melee.cooldown_remaining, k_buckler_cooldown);
    }
}

// Raises, then drops it with a disc on the next tick (T); returns the world after T.
WorldState raiseAndShootItDown(suit::SuitType suit, GameMap const& map) {
    WorldState w = worldOf(agentOf(k_wielder, suit, WeaponType::k_disc_launcher_s));
    w = tickWith(w, raise(), map);
    EXPECT_TRUE(wielder(w).live.melee.deployed);
    w = tickWith(w, holdAndFire(), map);
    EXPECT_FALSE(wielder(w).live.melee.deployed);
    return w;
}

TEST(BucklerShotDropTest, AHeldKeyNeverRaisesItAgainAfterAShotDrop) {
    ASSERT_GT(k_reraise_ticks, 1);
    GameMap const map = flatFloor();
    for (suit::SuitDescription const& row : suit::k_suits) {
        WorldState w = raiseAndShootItDown(row.type, map);
        for (int i = 1; i <= 3 * k_reraise_ticks; ++i) {
            w = tickWith(w, hold(), map);
            ASSERT_FALSE(wielder(w).live.melee.deployed) << row.name << " tick T+" << i;
        }
    }
}

TEST(BucklerShotDropTest, AFreshPressOneTickBeforeTheCooldownEndsIsRefused) {
    GameMap const map = flatFloor();
    for (suit::SuitDescription const& row : suit::k_suits) {
        WorldState w = raiseAndShootItDown(row.type, map);
        for (int i = 1; i < k_reraise_ticks - 1; ++i) w = tickWith(w, Keys{}, map);
        ASSERT_GE(wielder(w).live.vitals.energy, bucklerMinEnergy()) << "test setup " << row.name;
        w = tickWith(w, raise(), map);
        EXPECT_FALSE(wielder(w).live.melee.deployed) << row.name;
    }
}

TEST(BucklerShotDropTest, AFreshPressWhenTheCooldownEndsRaisesItThatTick) {
    GameMap const map = flatFloor();
    for (suit::SuitDescription const& row : suit::k_suits) {
        WorldState w = raiseAndShootItDown(row.type, map);
        for (int i = 1; i < k_reraise_ticks; ++i) w = tickWith(w, Keys{}, map);
        ASSERT_GE(wielder(w).live.vitals.energy, bucklerMinEnergy()) << "test setup " << row.name;
        w = tickWith(w, raise(), map);
        PlayerState const s = wielder(w);
        EXPECT_TRUE(s.live.melee.deployed) << row.name;
        EXPECT_EQ(s.live.melee.deployed_at, std::optional<TickPoint>(w.tick)) << row.name;
    }
}

TEST(BucklerShotDropTest, TheDropKeepsTheDeployTick) {
    GameMap const map = flatFloor();
    for (suit::SuitDescription const& row : suit::k_suits) {
        WorldState w = worldOf(agentOf(k_wielder, row.type, WeaponType::k_disc_launcher_s));
        w = tickWith(w, raise(), map);
        std::optional<TickPoint> const at = wielder(w).live.melee.deployed_at;
        ASSERT_TRUE(at.has_value()) << row.name;
        w = tickWith(w, holdAndFire(), map);
        ASSERT_FALSE(wielder(w).live.melee.deployed) << row.name;
        EXPECT_EQ(wielder(w).live.melee.deployed_at, at) << row.name;
    }
}

TEST(BucklerShotDropTest, AShotLongAfterTheLastCommitLeavesTheCooldownAtZero) {
    GameMap const map = flatFloor();
    for (suit::SuitDescription const& row : suit::k_suits) {
        WorldState w = worldOf(agentOf(k_wielder, row.type, WeaponType::k_disc_launcher_s));
        WorldStepEvents events;
        w = tickWith(w, Keys{false, false, true}, map, &events);
        ASSERT_TRUE(performed(events, ActionKind::k_fire)) << row.name;
        EXPECT_QUANTITY_EQ(wielder(w).live.melee.cooldown_remaining, 0 * ns);
        EXPECT_FALSE(wielder(w).live.melee.deployed) << row.name;
    }
}

TEST(BucklerShotDropTest, AShotAfterLettingGoMidCooldownOnlyDecaysTheCooldown) {
    GameMap const map = flatFloor();
    for (suit::SuitDescription const& row : suit::k_suits) {
        WorldState w = worldOf(agentOf(k_wielder, row.type, WeaponType::k_disc_launcher_s));
        w = tickWith(w, raise(), map);
        w = tickWith(w, Keys{}, map);
        ASSERT_FALSE(wielder(w).live.melee.deployed) << row.name;
        NanosecondI64 const before = wielder(w).live.melee.cooldown_remaining;
        ASSERT_GT(before, k_tick) << row.name;
        WorldStepEvents fire;
        w = tickWith(w, Keys{false, false, true}, map, &fire);
        ASSERT_TRUE(performed(fire, ActionKind::k_fire)) << row.name;
        EXPECT_QUANTITY_EQ(wielder(w).live.melee.cooldown_remaining, before - k_tick);
    }
}

TEST(BucklerShotDropTest, TheDropTickPaysThatTicksDrainAndNothingElse) {
    constexpr int k_held = 5;
    GameMap const map = flatFloor();
    for (suit::SuitDescription const& row : suit::k_suits) {
        WorldState w = worldOf(agentOf(k_wielder, row.type, WeaponType::k_disc_launcher_s));
        w = tickWith(w, raise(), map);
        for (int i = 0; i < k_held; ++i) w = tickWith(w, hold(), map);
        PlayerState const before = wielder(w);
        ASSERT_TRUE(before.live.melee.deployed) << row.name;
        ASSERT_TRUE(before.live.melee.deployed_at.has_value()) << row.name;
        w = tickWith(w, holdAndFire(), map);
        PlayerState const after = wielder(w);
        ASSERT_FALSE(after.live.melee.deployed) << row.name;
        NanosecondI64 const e = w.tick - *before.live.melee.deployed_at;
        EXPECT_EQ(after.live.vitals.energy,
                  before.live.vitals.energy -
                      (game::bucklerDrainSince(e) - game::bucklerDrainSince(e - k_tick)))
            << row.name;
    }
}

// --- Smoke: a raised buckler and a disc launcher against a target ---

struct Duel {
    std::vector<int> spawn_ticks;    // ticks on which a new disc of the wielder appeared
    std::vector<std::int32_t> pool;  // the wielder's pool after each tick
    std::vector<bool> up;            // the wielder's buckler after each tick
    std::vector<NanosecondI64> melee_cooldown;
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
        out.melee_cooldown.push_back(s->live.melee.cooldown_remaining);
    }
    return out;
}

constexpr std::int64_t k_ahead_mm = 8000;

TEST(BucklerSmokeTest, TheFirstDiscDropsTheBucklerThePoolRefillsAndTheTargetIsHit) {
    Duel const raised = duel(true, k_ahead_mm);
    Duel const plain = duel(false, k_ahead_mm);
    ASSERT_FALSE(raised.spawn_ticks.empty());
    ASSERT_FALSE(plain.spawn_ticks.empty());
    EXPECT_EQ(raised.spawn_ticks.front(), plain.spawn_ticks.front());
    ASSERT_EQ(raised.pool.size(), static_cast<std::size_t>(k_duel_ticks));
    auto const drop = static_cast<std::size_t>(raised.spawn_ticks.front());
    EXPECT_QUANTITY_EQ(raised.melee_cooldown[drop], meleeCooldown(WeaponType::k_buckler));
    for (std::size_t i = drop; i < raised.up.size(); ++i) EXPECT_FALSE(raised.up[i]) << i;
    EXPECT_GT(raised.pool.back(), raised.pool[drop]);
    EXPECT_GT(raised.target_damage, 0);
}

}  // namespace
}  // namespace unbound
