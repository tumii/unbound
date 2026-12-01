/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// resolveSpeedLanceHits (direct calls on hand-built agents), step()'s hold-to-deploy rule, and a
// stepWorld smoke charge of a light lancer into a standing heavy. Relations only: every target is
// placed relative to speedLanceAxis(), every damage figure is read off speedLanceHitpoints /
// reducedArmorDamage / the suit table, never a literal.
#include "src/unbound/physics/speed_lance.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/melee_table.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/game/armor_hit.hpp"
#include "unbound/game/speed_lance.hpp"
#include "unbound/kinematics/speed_lance.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using weapon::WeaponType;

constexpr auto k_melee_slot = static_cast<std::size_t>(InventorySlot::k_melee);
constexpr std::uint16_t k_half_turn = 32768;
TickPoint const k_now = tickFromNanos(1'000'000'000);

Vec3<double> toMm(Vec3<Length> const& v) {
    return {v.x.numerical_value_in(mm), v.y.numerical_value_in(mm), v.z.numerical_value_in(mm)};
}

Vec3<double> feetMm(PlayerState const& p) {
    return {static_cast<double>(p.live.body.position.x.numerical_value_in(mm)),
            static_cast<double>(p.live.body.position.y.numerical_value_in(mm)),
            static_cast<double>(p.live.body.position.z.numerical_value_in(mm))};
}

void placeFeet(PlayerState& p, Vec3<double> const& feet_mm) {
    p.live.body.position = Vec3Point<ExactLength>{exactLengthFromMm(std::llround(feet_mm.x)),
                                                  exactLengthFromMm(std::llround(feet_mm.y)),
                                                  exactLengthFromMm(std::llround(feet_mm.z))};
    p.live.body.prev_position = p.live.body.position;
}

Vec3<ExactSpeed> velocityMmS(Vec3<double> const& v_mm_s) {
    return {std::llround(v_mm_s.x) * mm / s, std::llround(v_mm_s.y) * mm / s,
            std::llround(v_mm_s.z) * mm / s};
}

PlayerState body(std::uint64_t id, suit::SuitType suit, std::uint8_t team = 0) {
    PlayerState p;
    p.spawn.agent_id = id;
    p.spawn.suit_type = suit;
    p.spawn.team_id = team;
    p.live.vitals.energy = suit::describe(suit).energy;
    p.live.vitals.armor = 100'000;
    p.live.vitals.shield = 100;
    p.live.body.grounded = true;
    return p;
}

// A deployed lancer at the origin looking along `yaw` (pitch 0).
PlayerState lancer(std::uint64_t id, std::uint16_t yaw = 0, std::uint8_t team = 0) {
    PlayerState p = body(id, suit::SuitType::k_light, team);
    p.spawn.loadout.weapons[k_melee_slot] = WeaponType::k_speed_lance;
    p.live.look.view_yaw = yaw;
    p.live.melee.deployed = true;
    return p;
}

// The point a fraction `u` of the way from `a`'s lance butt to its tip, in mm.
Vec3<double> alongLance(PlayerState const& a, double u) {
    SpeedLanceAxis const axis = speedLanceAxis(a);
    Vec3<double> const butt = toMm(axis.butt);
    Vec3<double> const tip = toMm(axis.tip);
    return butt + (tip - butt) * u;
}

// A target of `suit` whose capsule centre sits at `centre_mm`.
PlayerState targetCentredAt(std::uint64_t id, suit::SuitType suit, Vec3<double> const& centre_mm,
                            std::uint8_t team = 0) {
    PlayerState t = body(id, suit, team);
    double const half_height = suitCapsule(suit).heightMm().numerical_value_in(mm) / 2.0;
    placeFeet(t, centre_mm - Vec3<double>{0.0, 0.0, half_height});
    return t;
}

std::int32_t reductionOf(suit::SuitType s) { return suit::describe(s).armor_damage_reduction; }

double pushMmS(PlayerState const& t) {
    return (meleeOf(WeaponType::k_speed_lance).hit_impulse / suit::describe(t.spawn.suit_type).mass)
        .numerical_value_in(mm / s);
}

// --- resolveSpeedLanceHits ---------------------------------------------------------------------

TEST(ResolveSpeedLanceHitsTest, NoDeployedAgentChangesNothing) {
    PlayerState a = lancer(1);
    a.live.melee.deployed = false;
    PlayerState const t = targetCentredAt(2, suit::SuitType::k_heavy, alongLance(a, 0.9));
    ASSERT_TRUE(speedLanceTouches(speedLanceAxis(a), t)) << "test setup";
    std::vector<PlayerState> agents = {a, t};
    std::vector<DamageEvent> events;
    resolveSpeedLanceHits(flatFloor(), &agents, k_now, &events, false);
    EXPECT_EQ(agents[1].live.vitals.armor, t.live.vitals.armor);
    EXPECT_EQ(agents[1].live.body.velocity.x, t.live.body.velocity.x);
    EXPECT_FALSE(agents[1].live.vitals.last_damage.has_value());
    EXPECT_TRUE(events.empty());
}

TEST(ResolveSpeedLanceHitsTest, ADeployedLanceReachingNothingStaysOutWithNoEvent) {
    PlayerState const a = lancer(1);
    PlayerState t = body(2, suit::SuitType::k_heavy);
    placeFeet(t, Vec3<double>{-50'000.0, 0.0, 0.0});
    ASSERT_FALSE(speedLanceTouches(speedLanceAxis(a), t)) << "test setup";
    std::vector<PlayerState> agents = {a, t};
    std::vector<DamageEvent> events;
    resolveSpeedLanceHits(flatFloor(), &agents, k_now, &events, false);
    EXPECT_TRUE(agents[0].live.melee.deployed);
    EXPECT_EQ(agents[1].live.vitals.armor, t.live.vitals.armor);
    EXPECT_TRUE(events.empty());
}

TEST(ResolveSpeedLanceHitsTest, ALoneLancerNeverStrikesItself) {
    std::vector<PlayerState> agents = {lancer(1)};
    std::vector<DamageEvent> events;
    resolveSpeedLanceHits(flatFloor(), &agents, k_now, &events, true);
    EXPECT_TRUE(agents[0].live.melee.deployed);
    EXPECT_EQ(agents[0].live.vitals.armor, lancer(1).live.vitals.armor);
    EXPECT_TRUE(events.empty());
}

// One target reached by a charging lancer: speed-scaled reduced armour damage, no shield touched,
// a push of hit_impulse / mass along the lance, the lance retracts, one event.
TEST(ResolveSpeedLanceHitsTest, OneTargetReachedTakesTheSpeedDamageAPushAndOneEvent) {
    for (suit::SuitDescription const& row : suit::k_suits) {
        PlayerState a = lancer(1);
        Vec3<double> const dir = speedLanceAxis(a).direction;
        a.live.body.velocity = velocityMmS(dir * 30'000.0);
        PlayerState const t = targetCentredAt(2, row.type, alongLance(a, 0.8));
        ASSERT_TRUE(speedLanceTouches(speedLanceAxis(a), t)) << row.name;

        Speed const closing =
            speedLanceClosingSpeed(a.live.body.velocity, t.live.body.velocity, dir);
        std::int32_t const removed =
            reducedArmorDamage(speedLanceHitpoints(closing), reductionOf(row.type));
        ASSERT_GT(removed, 0) << row.name;

        std::vector<PlayerState> agents = {a, t};
        std::vector<DamageEvent> events;
        resolveSpeedLanceHits(flatFloor(), &agents, k_now, &events, false);
        PlayerState const& hit = agents[1];

        EXPECT_FALSE(agents[0].live.melee.deployed) << row.name;
        EXPECT_EQ(hit.live.vitals.armor, t.live.vitals.armor - removed) << row.name;
        EXPECT_EQ(hit.live.vitals.shield, t.live.vitals.shield) << row.name;
        ASSERT_TRUE(hit.live.vitals.last_damage.has_value()) << row.name;
        EXPECT_EQ(*hit.live.vitals.last_damage, k_now) << row.name;

        Vec3<double> const push = dir * pushMmS(t);
        EXPECT_QUANTITY_NEAR(hit.live.body.velocity.x, push.x * mm / s, 1.0 * mm / s) << row.name;
        EXPECT_QUANTITY_NEAR(hit.live.body.velocity.y, push.y * mm / s, 1.0 * mm / s) << row.name;
        EXPECT_QUANTITY_NEAR(hit.live.body.velocity.z, push.z * mm / s, 1.0 * mm / s) << row.name;

        ASSERT_EQ(events.size(), 1U) << row.name;
        DamageEvent const& e = events[0];
        EXPECT_EQ(e.source_owner, 1U);
        EXPECT_EQ(e.target_agent, 2U);
        EXPECT_EQ(e.amount, removed);
        EXPECT_EQ(e.source, DamageSource::k_melee);
        EXPECT_EQ(e.weapon, WeaponType::k_speed_lance);
        EXPECT_EQ(e.velocity.x, hit.live.body.velocity.x - t.live.body.velocity.x);
        EXPECT_EQ(e.velocity.y, hit.live.body.velocity.y - t.live.body.velocity.y);
        EXPECT_EQ(e.velocity.z, hit.live.body.velocity.z - t.live.body.velocity.z);
        Vec3<double> toward = feetMm(a) - feetMm(t);
        toward.z = 0.0;
        EXPECT_EQ(e.source_yaw, damageYawToward(toward));
    }
}

// A lance hit at rest deals exactly the base, reduced.
TEST(ResolveSpeedLanceHitsTest, AHitAtRelativeRestDealsTheReducedBase) {
    PlayerState const a = lancer(1);
    PlayerState const t = targetCentredAt(2, suit::SuitType::k_medium, alongLance(a, 0.9));
    std::vector<PlayerState> agents = {a, t};
    std::vector<DamageEvent> events;
    resolveSpeedLanceHits(flatFloor(), &agents, k_now, &events, false);
    EXPECT_EQ(t.live.vitals.armor - agents[1].live.vitals.armor,
              reducedArmorDamage(k_speed_lance_base_hitpoints, reductionOf(t.spawn.suit_type)));
}

TEST(ResolveSpeedLanceHitsTest, ATargetRunningAwayFasterThanTheWielderTakesOnlyTheReducedBase) {
    PlayerState a = lancer(1);
    Vec3<double> const dir = speedLanceAxis(a).direction;
    a.live.body.velocity = velocityMmS(dir * 20'000.0);
    PlayerState t = targetCentredAt(2, suit::SuitType::k_heavy, alongLance(a, 0.9));
    t.live.body.velocity = velocityMmS(dir * 40'000.0);
    std::vector<PlayerState> agents = {a, t};
    std::vector<DamageEvent> events;
    resolveSpeedLanceHits(flatFloor(), &agents, k_now, &events, false);
    EXPECT_EQ(t.live.vitals.armor - agents[1].live.vitals.armor,
              reducedArmorDamage(k_speed_lance_base_hitpoints, reductionOf(t.spawn.suit_type)));
}

TEST(ResolveSpeedLanceHitsTest, OfTwoTargetsReachedOnlyTheNearerAlongTheLanceIsHit) {
    PlayerState const a = lancer(1);
    // The nearer target comes later in vector order, so order cannot be what picks it.
    PlayerState const far = targetCentredAt(2, suit::SuitType::k_heavy, alongLance(a, 0.95));
    PlayerState const near = targetCentredAt(3, suit::SuitType::k_heavy, alongLance(a, 0.4));
    ASSERT_TRUE(speedLanceTouches(speedLanceAxis(a), far));
    ASSERT_TRUE(speedLanceTouches(speedLanceAxis(a), near));
    std::vector<PlayerState> agents = {a, far, near};
    std::vector<DamageEvent> events;
    resolveSpeedLanceHits(flatFloor(), &agents, k_now, &events, false);
    EXPECT_EQ(agents[1].live.vitals.armor, far.live.vitals.armor);
    EXPECT_LT(agents[2].live.vitals.armor, near.live.vitals.armor);
    ASSERT_EQ(events.size(), 1U);
    EXPECT_EQ(events[0].target_agent, 3U);
}

TEST(ResolveSpeedLanceHitsTest, ATeammateInFrontIsPassedOverWithoutFriendlyFireAndHitWithIt) {
    PlayerState const a = lancer(1, 0, 1);
    PlayerState const mate = targetCentredAt(2, suit::SuitType::k_heavy, alongLance(a, 0.4), 1);
    PlayerState const enemy = targetCentredAt(3, suit::SuitType::k_heavy, alongLance(a, 0.95), 2);
    {
        std::vector<PlayerState> agents = {a, mate, enemy};
        std::vector<DamageEvent> events;
        resolveSpeedLanceHits(flatFloor(), &agents, k_now, &events, false);
        EXPECT_EQ(agents[1].live.vitals.armor, mate.live.vitals.armor);
        EXPECT_LT(agents[2].live.vitals.armor, enemy.live.vitals.armor);
        ASSERT_EQ(events.size(), 1U);
        EXPECT_EQ(events[0].target_agent, 3U);
    }
    {
        std::vector<PlayerState> agents = {a, mate, enemy};
        std::vector<DamageEvent> events;
        resolveSpeedLanceHits(flatFloor(), &agents, k_now, &events, true);
        EXPECT_LT(agents[1].live.vitals.armor, mate.live.vitals.armor);
        EXPECT_EQ(agents[2].live.vitals.armor, enemy.live.vitals.armor);
        ASSERT_EQ(events.size(), 1U);
        EXPECT_EQ(events[0].target_agent, 2U);
    }
}

// Two lancers face to face, each lance reaching the other (the second is the first turned half
// a turn about the vertical halfway between them): both land, in either vector order.
TEST(ResolveSpeedLanceHitsTest, MutualLancesBothLand) {
    PlayerState const a = lancer(1);
    Vec3<double> const tip = toMm(speedLanceAxis(a).tip);
    PlayerState b = lancer(2, k_half_turn);
    placeFeet(b, Vec3<double>{tip.x, tip.y, 0.0});
    ASSERT_TRUE(speedLanceTouches(speedLanceAxis(a), b)) << "test setup";
    ASSERT_TRUE(speedLanceTouches(speedLanceAxis(b), a)) << "test setup";
    for (bool const swapped : {false, true}) {
        std::vector<PlayerState> agents = swapped ? std::vector{b, a} : std::vector{a, b};
        std::vector<DamageEvent> events;
        resolveSpeedLanceHits(flatFloor(), &agents, k_now, &events, false);
        EXPECT_EQ(events.size(), 2U) << swapped;
        for (PlayerState const& p : agents) {
            EXPECT_FALSE(p.live.melee.deployed) << swapped;
            EXPECT_LT(p.live.vitals.armor, a.live.vitals.armor) << swapped;
        }
    }
}

// A target the first lancer kills is also struck by a second: the second lance still retracts,
// and no second event, push or damage stamp follows.
TEST(ResolveSpeedLanceHitsTest, ATargetKilledByTheFirstLanceGivesTheSecondARetractAndNoEvent) {
    PlayerState const a1 = lancer(1, 0, 1);
    PlayerState t = targetCentredAt(3, suit::SuitType::k_heavy, alongLance(a1, 0.9), 2);
    t.live.vitals.armor = 1;
    // a2 is a1 turned half a turn about t's feet: its lance reaches t from the other side.
    Vec3<double> const pivot = feetMm(t);
    PlayerState a2 = lancer(2, k_half_turn, 1);
    placeFeet(a2, Vec3<double>{2.0 * pivot.x, 2.0 * pivot.y, 0.0});
    ASSERT_TRUE(speedLanceTouches(speedLanceAxis(a2), t)) << "test setup";
    ASSERT_FALSE(speedLanceTouches(speedLanceAxis(a1), a2)) << "test setup";

    std::vector<PlayerState> agents = {a1, a2, t};
    std::vector<DamageEvent> events;
    resolveSpeedLanceHits(flatFloor(), &agents, k_now, &events, false);
    EXPECT_FALSE(agents[0].live.melee.deployed);
    EXPECT_FALSE(agents[1].live.melee.deployed);
    EXPECT_EQ(agents[2].live.vitals.armor, 0);
    ASSERT_EQ(events.size(), 1U);
    EXPECT_EQ(events[0].source_owner, 1U);
    // Only the first hit's push.
    EXPECT_QUANTITY_NEAR(agents[2].live.body.velocity.x,
                         speedLanceAxis(a1).direction.x * pushMmS(t) * mm / s, 1.0 * mm / s);
}

TEST(ResolveSpeedLanceHitsTest, ATargetWithNoArmourIsNoCandidate) {
    PlayerState const a = lancer(1);
    PlayerState t = targetCentredAt(2, suit::SuitType::k_heavy, alongLance(a, 0.9));
    t.live.vitals.armor = 0;
    std::vector<PlayerState> agents = {a, t};
    std::vector<DamageEvent> events;
    resolveSpeedLanceHits(flatFloor(), &agents, k_now, &events, false);
    EXPECT_TRUE(agents[0].live.melee.deployed);
    EXPECT_TRUE(events.empty());
}

TEST(ResolveSpeedLanceHitsTest, ASpawnHeldTargetTakesNoDamageButTheLanceRetracts) {
    PlayerState const a = lancer(1);
    PlayerState t = targetCentredAt(2, suit::SuitType::k_heavy, alongLance(a, 0.9));
    t.live.vitals.spawn_hold_remaining_ns = 1'000'000'000 * ns;
    std::vector<PlayerState> agents = {a, t};
    std::vector<DamageEvent> events;
    resolveSpeedLanceHits(flatFloor(), &agents, k_now, &events, false);
    EXPECT_FALSE(agents[0].live.melee.deployed);
    EXPECT_EQ(agents[1].live.vitals.armor, t.live.vitals.armor);
    EXPECT_FALSE(agents[1].live.vitals.last_damage.has_value());
    EXPECT_TRUE(events.empty());
}

TEST(ResolveSpeedLanceHitsTest, NullDamageOutGivesTheSameStateChanges) {
    PlayerState a = lancer(1);
    a.live.body.velocity = velocityMmS(speedLanceAxis(a).direction * 25'000.0);
    PlayerState const t = targetCentredAt(2, suit::SuitType::k_medium, alongLance(a, 0.7));
    std::vector<PlayerState> with = {a, t};
    std::vector<PlayerState> without = {a, t};
    std::vector<DamageEvent> events;
    resolveSpeedLanceHits(flatFloor(), &with, k_now, &events, false);
    resolveSpeedLanceHits(flatFloor(), &without, k_now, nullptr, false);
    ASSERT_EQ(events.size(), 1U);
    for (std::size_t i = 0; i < with.size(); ++i) {
        EXPECT_EQ(with[i].live.melee.deployed, without[i].live.melee.deployed) << i;
        EXPECT_EQ(with[i].live.vitals.armor, without[i].live.vitals.armor) << i;
        EXPECT_EQ(with[i].live.body.velocity.x, without[i].live.body.velocity.x) << i;
        EXPECT_EQ(with[i].live.body.velocity.y, without[i].live.body.velocity.y) << i;
        EXPECT_EQ(with[i].live.body.velocity.z, without[i].live.body.velocity.z) << i;
    }
}

// --- step()'s hold-to-deploy rule --------------------------------------------------------------

PlayerState stepper(std::uint8_t current_slot = static_cast<std::uint8_t>(k_melee_slot)) {
    PlayerState p = body(1, suit::SuitType::k_light);
    p.spawn.loadout.weapons[k_melee_slot] = WeaponType::k_speed_lance;
    p.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] =
        WeaponType::k_pistol;
    p.live.slots.magazine_rounds[static_cast<std::size_t>(InventorySlot::k_weapon_1)] =
        magazineRounds(WeaponType::k_pistol);
    p.live.slots.current = current_slot;
    return p;
}

PlayerInputState meleeKey(bool pressed, bool held) {
    PlayerInputState in;
    in.intents.melee_pressed = pressed;
    in.controls.melee_held = held;
    return in;
}

TEST(StepSpeedLanceTest, TheKeyHeldKeepsTheLanceOutAndItsReleaseRetractsIt) {
    GameMap const map = flatFloor();
    AgentStep s = step(stepper(), meleeKey(true, true), k_now, map);
    ASSERT_TRUE(s.output.melee_committed);
    EXPECT_TRUE(s.state.live.melee.deployed);
    for (int i = 0; i < 20; ++i) {
        s = step(s.state, meleeKey(false, true), k_now, map);
        EXPECT_TRUE(s.state.live.melee.deployed) << i;
        EXPECT_FALSE(s.output.melee_committed) << i;
    }
    s = step(s.state, meleeKey(false, false), k_now, map);
    EXPECT_FALSE(s.state.live.melee.deployed);
}

TEST(StepSpeedLanceTest, ATapIsOutExactlyOnTheCommitTick) {
    GameMap const map = flatFloor();
    AgentStep const first = step(stepper(), meleeKey(true, true), k_now, map);
    EXPECT_TRUE(first.state.live.melee.deployed);
    AgentStep const second = step(first.state, meleeKey(false, false), k_now, map);
    EXPECT_FALSE(second.state.live.melee.deployed);
}

TEST(StepSpeedLanceTest, FireHeldWithTheMeleeSlotEquippedKeepsItOutAnotherSlotDoesNot) {
    GameMap const map = flatFloor();
    PlayerInputState fire;
    fire.controls.fire_held = true;
    {
        AgentStep const first = step(stepper(), meleeKey(true, false), k_now, map);
        ASSERT_TRUE(first.state.live.melee.deployed);
        EXPECT_TRUE(step(first.state, fire, k_now, map).state.live.melee.deployed);
    }
    {
        auto const w1 = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
        AgentStep const first = step(stepper(w1), meleeKey(true, false), k_now, map);
        ASSERT_TRUE(first.state.live.melee.deployed);
        EXPECT_FALSE(step(first.state, fire, k_now, map).state.live.melee.deployed);
    }
}

TEST(StepSpeedLanceTest, ASpawnHeldBodyNeverDeploys) {
    GameMap const map = flatFloor();
    PlayerState p = stepper();
    p.live.vitals.spawn_hold_remaining_ns = 1'000'000'000 * ns;
    AgentStep s = step(p, meleeKey(true, true), k_now, map);
    EXPECT_FALSE(s.output.melee_committed);
    EXPECT_FALSE(s.state.live.melee.deployed);
    s = step(s.state, meleeKey(false, true), k_now, map);
    EXPECT_FALSE(s.state.live.melee.deployed);
}

TEST(StepSpeedLanceTest, AHeldKeyNeverRedeploysByItself) {
    GameMap const map = flatFloor();
    AgentStep s = step(stepper(), meleeKey(true, true), k_now, map);
    s.state.live.melee.deployed = false;  // as a landing hit leaves it
    int const ticks =
        static_cast<int>(meleeCooldown(WeaponType::k_speed_lance).numerical_value_in(ns) /
                         k_physics_tick_ns) +
        5;
    for (int i = 0; i < ticks; ++i) {
        s = step(s.state, meleeKey(false, true), k_now, map);
        EXPECT_FALSE(s.state.live.melee.deployed) << i;
    }
}

// A press one tick before the cooldown has run out is ignored; on the tick it runs out it deploys.
TEST(StepSpeedLanceTest, APressDeploysFromTheTickTheCooldownEndsNotOneBefore) {
    GameMap const map = flatFloor();
    AgentStep s = step(stepper(), meleeKey(true, false), k_now, map);
    ASSERT_TRUE(s.output.melee_committed);
    NanosecondI64 const dt = k_physics_tick_ns * ns;
    std::vector<PlayerState> history = {s.state};
    while (history.back().live.melee.cooldown_remaining > dt) {
        history.push_back(step(history.back(), meleeKey(false, false), k_now, map).state);
        ASSERT_LT(history.size(), 10'000U);
    }
    ASSERT_GE(history.size(), 2U);
    PlayerState const one_before = history[history.size() - 2];
    AgentStep const early = step(one_before, meleeKey(true, true), k_now, map);
    EXPECT_FALSE(early.output.melee_committed);
    EXPECT_FALSE(early.state.live.melee.deployed);
    AgentStep const ready = step(history.back(), meleeKey(true, true), k_now, map);
    EXPECT_TRUE(ready.output.melee_committed);
    EXPECT_TRUE(ready.state.live.melee.deployed);
}

TEST(StepSpeedLanceTest, AGunFiresNothingWhileTheLanceIsOutAndFiresAfter) {
    GameMap const map = flatFloor();
    auto const w1 = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    PlayerInputState in = meleeKey(true, true);
    in.intents.select_slot = w1;
    in.controls.fire_held = true;
    in.intents.fire_pressed = true;
    AgentStep s = step(stepper(w1), in, k_now, map);
    ASSERT_TRUE(s.state.live.melee.deployed);
    EXPECT_FALSE(s.output.fire_requested);
    in.intents.melee_pressed = false;
    s = step(s.state, in, k_now, map);
    ASSERT_TRUE(s.state.live.melee.deployed);
    EXPECT_FALSE(s.output.fire_requested);
    in.controls.melee_held = false;
    s = step(s.state, in, k_now, map);
    EXPECT_FALSE(s.state.live.melee.deployed);
    EXPECT_TRUE(s.output.fire_requested);
}

// --- Smoke: a light lancer charges a standing heavy through stepWorld --------------------------

struct Charge {
    std::optional<DamageEvent> hit;
    std::int32_t armor_before = 0;
    std::optional<std::int32_t> armor_after;  // nullopt: the heavy is gone (dead, pruned)
    Speed closing_at_start{};
    // From the states the hit tick starts from (the end of the tick before): the target's velocity
    // after the lance pass is not final for its tick, so the hit tick's own result is not used.
    Speed closing_before_hit{};
    int hit_tick = -1;
};

enum class ChargeStart { k_airborne, k_grounded_skiing };

PlayerState const* findAgent(WorldState const& w, std::uint64_t id) {
    for (PlayerState const& p : w.agents)
        if (p.spawn.agent_id == id) return &p;
    return nullptr;
}

Charge charge(Speed closing_target, ChargeStart start = ChargeStart::k_airborne) {
    GameMap const map = flatFloor();
    WorldState w;
    w.rules.constraint = freeHeading();
    // Airborne: both bodies start at the same height and fall together, so no ground friction
    // eats the charge before contact. Grounded: both on the floor, the wielder skiing.
    bool const airborne = start == ChargeStart::k_airborne;
    double const k_height_mm = airborne ? 3000.0 : 0.0;
    PlayerState a = lancer(1, 0, 1);
    a.live.melee.deployed = false;
    a.live.body.grounded = !airborne;
    placeFeet(a, Vec3<double>{0.0, 0.0, k_height_mm});
    Vec3<double> dir = speedLanceAxis(a).direction;
    Vec3<double> horizontal{dir.x, dir.y, 0.0};
    horizontal = horizontal * (1.0 / std::sqrt(dot(horizontal, horizontal)));
    // Along the lance's horizontal heading, fast enough that the projection on the lance is the
    // wanted closing speed.
    double const speed_mm_s = closing_target.numerical_value_in(mm / s) / dot(horizontal, dir);
    a.live.body.velocity = velocityMmS(horizontal * speed_mm_s);
    PlayerState t = body(2, suit::SuitType::k_heavy, 2);
    t.live.vitals.armor = suit::describe(suit::SuitType::k_heavy).armor;
    Vec3<double> const tip = toMm(speedLanceAxis(a).tip);
    t.live.body.grounded = !airborne;
    placeFeet(
        t, Vec3<double>{tip.x + horizontal.x * 4000.0, tip.y + horizontal.y * 4000.0, k_height_mm});
    w.agents = {a, t};

    Charge out;
    out.armor_before = t.live.vitals.armor;
    out.closing_at_start = speedLanceClosingSpeed(a.live.body.velocity, t.live.body.velocity, dir);
    for (int i = 0; i < 120 && !out.hit; ++i) {
        WorldInput input;
        for (std::size_t k = 0; k < w.agents.size(); ++k) {
            PlayerInputState in;
            in.controls.tick = w.tick + k_physics_tick_ns * ns;
            if (w.agents[k].spawn.agent_id == 1) {
                in.intents.melee_pressed = i == 0;
                in.controls.melee_held = true;
                in.controls.ski_held = !airborne;
            }
            input.agent_inputs.push_back(AgentInput(in));
        }
        WorldState const before = w;
        WorldStepEvents events;
        w = stepWorld(w, input, map, nullptr, &events);
        for (DamageEvent const& e : events.damage) {
            if (e.source_owner == 1 && e.weapon == WeaponType::k_speed_lance) out.hit = e;
        }
        if (out.hit) {
            out.hit_tick = i;
            PlayerState const* wielder = findAgent(before, 1);
            PlayerState const* struck = findAgent(before, 2);
            if (wielder != nullptr && struck != nullptr) {
                out.closing_before_hit =
                    speedLanceClosingSpeed(wielder->live.body.velocity, struck->live.body.velocity,
                                           speedLanceAxis(*wielder).direction);
            }
        }
    }
    if (PlayerState const* h = findAgent(w, 2)) out.armor_after = h->live.vitals.armor;
    return out;
}

TEST(SpeedLanceSmokeTest, AChargeAtTheOneShotSpeedKillsAStandingHeavy) {
    Charge const c = charge(speedLanceOneShotSpeed(suit::SuitType::k_heavy) * 1.15);
    ASSERT_TRUE(c.hit.has_value()) << "no lance hit within the run";
    EXPECT_EQ(c.hit->target_agent, 2U);
    EXPECT_EQ(c.hit->source, DamageSource::k_melee);
    EXPECT_TRUE(!c.armor_after.has_value() || *c.armor_after <= 0)
        << "removed " << c.hit->amount << " of " << c.armor_before << "; closing before the hit "
        << c.closing_before_hit.numerical_value_in(m / s) << " m/s, one-shot "
        << speedLanceOneShotSpeed(suit::SuitType::k_heavy).numerical_value_in(m / s) << ", tick "
        << c.hit_tick;
}

// Skiing on the ground keeps enough of the charge for the same one-shot.
TEST(SpeedLanceSmokeTest, AGroundedSkiingChargeAtTheOneShotSpeedKillsAStandingHeavy) {
    Charge const c = charge(speedLanceOneShotSpeed(suit::SuitType::k_heavy) * 1.15,
                            ChargeStart::k_grounded_skiing);
    ASSERT_TRUE(c.hit.has_value()) << "no lance hit within the run";
    EXPECT_TRUE(!c.armor_after.has_value() || *c.armor_after <= 0)
        << "removed " << c.hit->amount << " of " << c.armor_before << "; closing before the hit "
        << c.closing_before_hit.numerical_value_in(m / s) << " m/s, one-shot "
        << speedLanceOneShotSpeed(suit::SuitType::k_heavy).numerical_value_in(m / s);
}

TEST(SpeedLanceSmokeTest, AChargeAtAThirdOfThatSpeedHurtsButLeavesTheHeavyAlive) {
    Charge const c = charge(speedLanceOneShotSpeed(suit::SuitType::k_heavy) / 3.0);
    ASSERT_TRUE(c.hit.has_value()) << "no lance hit within the run";
    ASSERT_TRUE(c.armor_after.has_value()) << "the heavy died";
    std::int32_t const r = reductionOf(suit::SuitType::k_heavy);
    std::int32_t const lost = c.armor_before - *c.armor_after;
    EXPECT_EQ(lost, c.hit->amount);
    EXPECT_GT(*c.armor_after, 0);
    // The closing speed is read one tick before the hit (the hit tick's own velocities are not
    // final); within that one airborne tick both bodies fall alike and only drag slows the
    // charge, so the hit lies between that speed's damage and the damage of 95 % of it.
    ASSERT_GT(c.closing_before_hit, 0.0 * m / s);
    EXPECT_LE(lost, reducedArmorDamage(speedLanceHitpoints(c.closing_before_hit), r));
    EXPECT_GE(lost, reducedArmorDamage(speedLanceHitpoints(c.closing_before_hit * 0.95), r));
    EXPECT_GT(lost, reducedArmorDamage(k_speed_lance_base_hitpoints, r));
}

// --- Apply mode: an authored k_melee_swing deploys as the decided one --------------------------

struct Applied {
    WorldState world;
    std::vector<AgentAction> actions;
    std::size_t rejected = 0;
};

WorldState worldOf(PlayerState const& p) {
    WorldState w;
    w.agents = {p};
    return w;
}

Applied stepOne(WorldState const& prev, AgentInput const& input, GameMap const& map) {
    WorldInput wi;
    wi.agent_inputs.push_back(input);
    Applied out;
    WorldStepEvents events;
    out.world = stepWorld(prev, wi, map, nullptr, &events);
    for (AgentActionRecord const& r : events.actions) {
        AgentAction a = r.action;
        a.seq = out.actions.size() + 1;
        out.actions.push_back(a);
    }
    out.rejected = events.rejected_actions.size();
    return out;
}

PlayerInputState keyAt(TickPoint tick, bool pressed, bool held) {
    PlayerInputState in = meleeKey(pressed, held);
    in.controls.tick = tick;
    return in;
}

std::vector<AgentAction> meleeSwings(std::vector<AgentAction> const& actions) {
    std::vector<AgentAction> out;
    for (AgentAction const& a : actions)
        if (a.kind == ActionKind::k_melee_swing) out.push_back(a);
    return out;
}

TickPoint nextTickOf(WorldState const& w) { return w.tick + k_physics_tick_ns * ns; }

TEST(SpeedLanceApplyTest, AnInTimeAuthoredSwingWithTheKeyHeldDeploysAsTheDecidedOne) {
    GameMap const map = flatFloor();
    WorldState const w0 = worldOf(stepper());
    Applied const decided = stepOne(w0, AgentInput(keyAt(nextTickOf(w0), true, true)), map);
    std::vector<AgentAction> const swing = meleeSwings(decided.actions);
    ASSERT_EQ(swing.size(), 1U);
    PlayerControls controls = keyAt(nextTickOf(w0), false, true).controls;
    Applied const applied = stepOne(w0, AgentInput(controls, swing), map);
    EXPECT_EQ(applied.rejected, 0U);
    ASSERT_EQ(applied.world.agents.size(), 1U);
    EXPECT_TRUE(decided.world.agents[0].live.melee.deployed);
    EXPECT_EQ(applied.world.agents[0].live.melee.deployed,
              decided.world.agents[0].live.melee.deployed);
    EXPECT_EQ(applied.world.agents[0].live.melee.cooldown_remaining,
              decided.world.agents[0].live.melee.cooldown_remaining);

    // Held on, both stay out; released, both retract.
    for (bool const held : {true, false}) {
        WorldState const& d = decided.world;
        WorldState const& a = applied.world;
        Applied const d2 = stepOne(d, AgentInput(keyAt(nextTickOf(d), false, held)), map);
        Applied const a2 = stepOne(
            a, AgentInput(keyAt(nextTickOf(a), false, held).controls, std::vector<AgentAction>{}),
            map);
        EXPECT_EQ(d2.world.agents[0].live.melee.deployed, held);
        EXPECT_EQ(a2.world.agents[0].live.melee.deployed, held);
    }
}

// A late swing (authored `lag` ticks ago) applied with the key held deploys on the applying tick
// and back-dates its cooldown to the in-time swing's.
TEST(SpeedLanceApplyTest, ALateAuthoredSwingDeploysWithTheBackDatedCooldown) {
    GameMap const map = flatFloor();
    for (int const lag : {1, 3, 7}) {
        WorldState const w0 = worldOf(stepper());
        Applied const decided = stepOne(w0, AgentInput(keyAt(nextTickOf(w0), true, true)), map);
        std::vector<AgentAction> const swing = meleeSwings(decided.actions);
        ASSERT_EQ(swing.size(), 1U);

        WorldState in_time = decided.world;
        WorldState late = w0;
        for (int i = 0; i < lag; ++i) {
            in_time =
                stepOne(in_time, AgentInput(keyAt(nextTickOf(in_time), false, true)), map).world;
            late = stepOne(late, AgentInput(keyAt(nextTickOf(late), false, false)), map).world;
        }
        ASSERT_FALSE(late.agents[0].live.melee.deployed);
        Applied const applied =
            stepOne(late, AgentInput(keyAt(nextTickOf(late), false, true).controls, swing), map);
        EXPECT_EQ(applied.rejected, 0U) << lag;
        EXPECT_TRUE(applied.world.agents[0].live.melee.deployed) << lag;
        EXPECT_TRUE(in_time.agents[0].live.melee.deployed) << lag;
        EXPECT_EQ(applied.world.agents[0].live.melee.cooldown_remaining,
                  in_time.agents[0].live.melee.cooldown_remaining)
            << lag;
    }
}

// --- The buckler: held out like the lance, but never a lance attacker ---------------------------

// resolveSpeedLanceHits' \detail: only an agent with speedLanceOut(a) strikes, and a deployed
// buckler is no lance (left_hand.hpp). The target sits where a lance of the same agent would touch.
TEST(ResolveSpeedLanceHitsTest, ADeployedBucklerTouchingATargetStrikesNothing) {
    PlayerState a = lancer(1);
    a.live.body.velocity = velocityMmS(speedLanceAxis(a).direction * 25'000.0);
    PlayerState const t = targetCentredAt(2, suit::SuitType::k_heavy, alongLance(a, 0.9));
    ASSERT_TRUE(speedLanceTouches(speedLanceAxis(a), t)) << "test setup";
    a.spawn.loadout.weapons[k_melee_slot] = WeaponType::k_buckler;
    ASSERT_TRUE(a.live.melee.deployed);
    std::vector<PlayerState> agents = {a, t};
    std::vector<DamageEvent> events;
    resolveSpeedLanceHits(flatFloor(), &agents, k_now, &events, true);
    EXPECT_TRUE(agents[0].live.melee.deployed);
    EXPECT_EQ(agents[1].live.vitals.armor, t.live.vitals.armor);
    EXPECT_EQ(agents[1].live.vitals.shield, t.live.vitals.shield);
    EXPECT_EQ(agents[1].live.body.velocity.x, t.live.body.velocity.x);
    EXPECT_EQ(agents[1].live.body.velocity.y, t.live.body.velocity.y);
    EXPECT_EQ(agents[1].live.body.velocity.z, t.live.body.velocity.z);
    EXPECT_FALSE(agents[1].live.vitals.last_damage.has_value());
    EXPECT_TRUE(events.empty());
}

// --- Smoke: a buckler raised through stepWorld against a target in the sword's reach -----------

struct MeleeRun {
    PlayerState wielder;
    PlayerState target;
};

// Agent 1 (melee slot `melee`, slot current) and agent 2 a heavy on another team, both grounded on
// the flat floor, the target's centre a fraction `reach_fraction` of the sword's range straight
// ahead of the wielder (the sword's arc is centred on the look). `ticks` ticks of stepWorld, with
// the melee key pressed on the first and held throughout when `press` is set, no input otherwise.
MeleeRun runMelee(WeaponType melee, bool press, int ticks, double reach_fraction) {
    GameMap const map = flatFloor();
    WorldState w;
    w.rules.constraint = freeHeading();
    PlayerState a = body(1, suit::SuitType::k_medium, 1);
    a.spawn.loadout.weapons[k_melee_slot] = melee;
    a.live.slots.current = static_cast<std::uint8_t>(k_melee_slot);
    Vec3<double> dir = speedLanceAxis(lancer(1)).direction;
    Vec3<double> horizontal{dir.x, dir.y, 0.0};
    horizontal = horizontal * (1.0 / std::sqrt(dot(horizontal, horizontal)));
    double const reach_mm =
        meleeOf(WeaponType::k_sword).range.numerical_value_in(mm) * reach_fraction;
    PlayerState t = body(2, suit::SuitType::k_heavy, 2);
    t.live.vitals.armor = suit::describe(suit::SuitType::k_heavy).armor;
    placeFeet(t, horizontal * reach_mm);
    w.agents = {a, t};
    for (int i = 0; i < ticks; ++i) {
        WorldInput input;
        for (std::size_t k = 0; k < w.agents.size(); ++k) {
            PlayerInputState in;
            in.controls.tick = w.tick + k_physics_tick_ns * ns;
            if (press && w.agents[k].spawn.agent_id == 1) {
                in.intents.melee_pressed = i == 0;
                in.controls.melee_held = true;
            }
            input.agent_inputs.push_back(AgentInput(in));
        }
        WorldStepEvents events;
        w = stepWorld(w, input, map, nullptr, &events);
    }
    MeleeRun out;
    PlayerState const* wielder = findAgent(w, 1);
    PlayerState const* target = findAgent(w, 2);
    EXPECT_NE(wielder, nullptr);
    EXPECT_NE(target, nullptr);
    if (wielder != nullptr) out.wielder = *wielder;
    if (target != nullptr) out.target = *target;
    return out;
}

constexpr int k_melee_run_ticks = 30;
constexpr double k_reach_fraction = 0.6;

TEST(BucklerSmokeTest, TheSameSetupWithASwordHitsTheTarget) {
    // Guards the placement: the target is inside the sword's reach and arc.
    MeleeRun const quiet =
        runMelee(WeaponType::k_sword, false, k_melee_run_ticks, k_reach_fraction);
    MeleeRun const swung = runMelee(WeaponType::k_sword, true, k_melee_run_ticks, k_reach_fraction);
    EXPECT_LT(swung.target.live.vitals.armor, quiet.target.live.vitals.armor);
}

TEST(BucklerSmokeTest, ARaisedBucklerLeavesTheTargetExactlyAsNoInputDoesAndStaysDeployed) {
    MeleeRun const quiet =
        runMelee(WeaponType::k_buckler, false, k_melee_run_ticks, k_reach_fraction);
    MeleeRun const raised =
        runMelee(WeaponType::k_buckler, true, k_melee_run_ticks, k_reach_fraction);
    EXPECT_EQ(raised.target.live.vitals.armor, quiet.target.live.vitals.armor);
    EXPECT_EQ(raised.target.live.vitals.shield, quiet.target.live.vitals.shield);
    EXPECT_EQ(raised.target.live.body.velocity.x, quiet.target.live.body.velocity.x);
    EXPECT_EQ(raised.target.live.body.velocity.y, quiet.target.live.body.velocity.y);
    EXPECT_EQ(raised.target.live.body.velocity.z, quiet.target.live.body.velocity.z);
    EXPECT_TRUE(raised.wielder.live.melee.deployed);
    EXPECT_FALSE(quiet.wielder.live.melee.deployed);
}

}  // namespace
}  // namespace unbound
