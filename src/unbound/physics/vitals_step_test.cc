/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/vitals_step.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "src/unbound/physics/authored_actions.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/shield.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// vitals_step.hpp's stepEnergy, stepShield and overchargeAfter, from the header: every expected
// value is derived from the suit table and the named constants, never a literal tuning value.
namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr suit::SuitType k_suit = suit::SuitType::k_light;
constexpr std::uint64_t k_id = 4;
constexpr std::int64_t k_now_ns = 2000 * k_physics_tick_ns;
TickPoint const k_now = tickFromNanos(k_now_ns);
NanosecondI64 const k_tick = k_physics_tick_ns * ns;
double const k_tick_s = k_physics_tick.numerical_value_in(s);

suit::SuitDescription const& row() { return suit::describe(k_suit); }

PlayerState agent(std::int32_t energy) {
    PlayerState p;
    p.spawn.agent_id = k_id;
    p.spawn.suit_type = k_suit;
    p.live.vitals.energy = energy;
    return p;
}

std::int32_t regenPerTick() {
    return static_cast<std::int32_t>(row().energy_regen_per_second * k_tick_s);
}

std::int64_t jetMillisPerTick() {
    return std::llround(k_energy_drain_per_second * k_tick_s * 1000);
}

// The added speed whose share of the suit's thrust over one tick is 1.
Speed fullLockSpeed() { return Speed{thrustAccel(k_suit) * k_physics_tick}; }

// --- stepEnergy ---

TEST(StepEnergyTest, JettingDrainsWholeUnitsCarriesTheRemainderAndNeverRegenerates) {
    std::int64_t const drain = jetMillisPerTick();
    ASSERT_GT(drain, 0);
    ASSERT_GT(regenPerTick(), 0);
    PlayerState prev = agent(row().energy / 2);
    prev.live.body.ski_lock_drain_millis = 321;
    EnergyTick const t = stepEnergy(prev, 0, /*jetting=*/true, 0 * m / s, 0 * m / s);
    EXPECT_EQ(t.energy, row().energy / 2 - static_cast<std::int32_t>(drain / 1000));
    EXPECT_EQ(t.jet_drain_millis, static_cast<std::int32_t>(drain % 1000));
    EXPECT_EQ(t.ski_lock_drain_millis, 321);
    EXPECT_LE(t.energy, prev.live.vitals.energy);
}

TEST(StepEnergyTest, JetRemainderCarriesIntoTheNextTick) {
    std::int64_t const drain = jetMillisPerTick();
    PlayerState prev = agent(row().energy / 2);
    prev.live.body.jet_drain_millis = 999;
    EnergyTick const t = stepEnergy(prev, 0, true, 0 * m / s, 0 * m / s);
    EXPECT_EQ(t.energy, row().energy / 2 - static_cast<std::int32_t>((999 + drain) / 1000));
    EXPECT_EQ(t.jet_drain_millis, static_cast<std::int32_t>((999 + drain) % 1000));
}

TEST(StepEnergyTest, IdleTickRegeneratesAndCarriesBothRemainders) {
    ASSERT_GT(regenPerTick(), 0);
    PlayerState prev = agent(0);
    prev.live.body.jet_drain_millis = 17;
    prev.live.body.ski_lock_drain_millis = 23;
    EnergyTick const t = stepEnergy(prev, 0, false, 0 * m / s, 0 * m / s);
    EXPECT_EQ(t.energy, regenPerTick());
    EXPECT_EQ(t.jet_drain_millis, 17);
    EXPECT_EQ(t.ski_lock_drain_millis, 23);
}

TEST(StepEnergyTest, OverchargedPrevDoesNotRegenerate) {
    ASSERT_GT(regenPerTick(), 0);
    PlayerState prev = agent(0);
    prev.live.vitals.overcharge_remaining_ns = 5 * k_tick;
    EXPECT_EQ(stepEnergy(prev, 0, false, 0 * m / s, 0 * m / s).energy, 0);
}

TEST(StepEnergyTest, WantedLockAssistBlocksRegenEvenWhenUnfunded) {
    ASSERT_GT(thrustAccel(k_suit), 0 * m / s2);
    ASSERT_GT(regenPerTick(), 0);
    PlayerState const prev = agent(0);
    EnergyTick const t = stepEnergy(prev, 0, false, 0 * m / s, fullLockSpeed());
    EXPECT_EQ(t.energy, 0);
    EXPECT_EQ(t.ski_lock_drain_millis, 0);
}

TEST(StepEnergyTest, AppliedLockAssistDrainsItsShareAndCarriesTheRemainder) {
    ASSERT_GT(thrustAccel(k_suit), 0 * m / s2);
    std::int64_t const cost = jetMillisPerTick();  // share 1 costs the full jet drain
    PlayerState const prev = agent(row().energy / 2);
    EnergyTick const t = stepEnergy(prev, 0, false, fullLockSpeed(), fullLockSpeed());
    EXPECT_EQ(t.energy, row().energy / 2 - static_cast<std::int32_t>(cost / 1000));
    EXPECT_EQ(t.ski_lock_drain_millis, static_cast<std::int32_t>(cost % 1000));
    EXPECT_EQ(t.jet_drain_millis, 0);
}

TEST(StepEnergyTest, HalfLockShareCostsLessThanAFullOne) {
    ASSERT_GT(thrustAccel(k_suit), 0 * m / s2);
    PlayerState const prev = agent(row().energy / 2);
    EnergyTick const half = stepEnergy(prev, 0, false, fullLockSpeed() / 2, fullLockSpeed());
    EnergyTick const full = stepEnergy(prev, 0, false, fullLockSpeed(), fullLockSpeed());
    std::int64_t const half_total = std::int64_t{half.energy} * 1000 - half.ski_lock_drain_millis;
    std::int64_t const full_total = std::int64_t{full.energy} * 1000 - full.ski_lock_drain_millis;
    EXPECT_GT(half_total, full_total);
}

TEST(StepEnergyTest, EachDashCostsTheSuitDashCostAndTheDashTickStillRegenerates) {
    ASSERT_GT(row().dash_energy_cost, 0);
    PlayerState const prev = agent(row().energy);
    std::int32_t const one = stepEnergy(prev, 1, false, 0 * m / s, 0 * m / s).energy;
    std::int32_t const two = stepEnergy(prev, 2, false, 0 * m / s, 0 * m / s).energy;
    EXPECT_EQ(one, std::min(row().energy, row().energy - row().dash_energy_cost + regenPerTick()));
    EXPECT_EQ(two, std::clamp(row().energy - 2 * row().dash_energy_cost + regenPerTick(), 0,
                              row().energy));
}

TEST(StepEnergyTest, PoolIsClampedToTheSuitEnergy) {
    EXPECT_EQ(stepEnergy(agent(row().energy), 0, false, 0 * m / s, 0 * m / s).energy, row().energy);
    EXPECT_EQ(stepEnergy(agent(0), 0, true, 0 * m / s, 0 * m / s).energy, 0);
    std::size_t const many = static_cast<std::size_t>(row().energy / row().dash_energy_cost) + 2;
    EXPECT_EQ(stepEnergy(agent(row().energy), many, false, 0 * m / s, 0 * m / s).energy, 0);
}

TEST(StepEnergyTest, RemaindersStayBelowOneThousandOverManyTicks) {
    PlayerState prev = agent(row().energy);
    for (int i = 0; i < 500; ++i) {
        bool const jetting = (i % 3) != 0;
        Speed const lock = (i % 2 == 0) ? fullLockSpeed() * 0.37 : 0 * m / s;
        EnergyTick const t = stepEnergy(prev, 0, jetting, lock, lock);
        ASSERT_GE(t.jet_drain_millis, 0);
        ASSERT_LT(t.jet_drain_millis, 1000);
        ASSERT_GE(t.ski_lock_drain_millis, 0);
        ASSERT_LT(t.ski_lock_drain_millis, 1000);
        ASSERT_GE(t.energy, 0);
        ASSERT_LE(t.energy, row().energy);
        prev.live.vitals.energy = t.energy;
        prev.live.body.jet_drain_millis = t.jet_drain_millis;
        prev.live.body.ski_lock_drain_millis = t.ski_lock_drain_millis;
    }
}

TEST(StepEnergyTest, SpawnHoldIsNotRead) {
    PlayerState prev = agent(0);
    EnergyTick const free = stepEnergy(prev, 0, false, 0 * m / s, 0 * m / s);
    prev.live.vitals.spawn_hold_remaining_ns = 10 * k_tick;
    EnergyTick const held = stepEnergy(prev, 0, false, 0 * m / s, 0 * m / s);
    EXPECT_EQ(held.energy, free.energy);
}

// --- stepShield ---

// --- stepEnergy's jet_drain_share ---

TEST(StepEnergyTest, ShareOneAndTheDefaultedCallAgree) {
    for (bool jetting : {false, true}) {
        for (std::int32_t carry : {0, 500, 999}) {
            PlayerState prev = agent(row().energy / 2);
            prev.live.body.jet_drain_millis = carry;
            prev.live.body.ski_lock_drain_millis = carry;
            EnergyTick const dflt =
                stepEnergy(prev, 1, jetting, fullLockSpeed() / 2, fullLockSpeed());
            EnergyTick const one =
                stepEnergy(prev, 1, jetting, fullLockSpeed() / 2, fullLockSpeed(), 1.0);
            EXPECT_EQ(dflt.energy, one.energy);
            EXPECT_EQ(dflt.jet_drain_millis, one.jet_drain_millis);
            EXPECT_EQ(dflt.ski_lock_drain_millis, one.ski_lock_drain_millis);
        }
    }
}

TEST(StepEnergyTest, AHoverShareDrainsItsRoundedMillisPerTickAndEmptiesThePoolExactly) {
    double const share = k_gravity.numerical_value_in(mm / (s * s)) /
                         thrustAccel(k_suit).numerical_value_in(mm / (s * s));
    ASSERT_GT(share, 0.0);
    ASSERT_LT(share, 1.0);
    std::int64_t const per_tick = std::llround(k_energy_drain_per_second * k_tick_s * 1000 * share);
    PlayerState prev = agent(row().energy);
    std::int64_t paid_millis = 0;  // milli-energy charged so far: whole units left plus the carry
    bool reached_zero = false;
    for (int t = 0; t < 1'000'000 && !reached_zero; ++t) {
        EnergyTick const e = stepEnergy(prev, 0, true, 0 * m / s, 0 * m / s, share);
        ASSERT_LE(e.energy, prev.live.vitals.energy);
        ASSERT_GE(e.jet_drain_millis, 0);
        ASSERT_LT(e.jet_drain_millis, 1000);
        paid_millis += per_tick;
        if (e.energy > 0) {
            EXPECT_EQ(std::int64_t{row().energy} * 1000 - std::int64_t{e.energy} * 1000,
                      paid_millis - e.jet_drain_millis)
                << t;
        }
        reached_zero = e.energy == 0;
        prev.live.vitals.energy = e.energy;
        prev.live.body.jet_drain_millis = e.jet_drain_millis;
    }
    EXPECT_TRUE(reached_zero);
}

TEST(StepEnergyTest, ShareZeroDrainsNothingAndStillBlocksRegen) {
    ASSERT_GT(regenPerTick(), 0);
    PlayerState prev = agent(row().energy / 2);
    prev.live.body.jet_drain_millis = 400;
    EnergyTick const e = stepEnergy(prev, 0, true, 0 * m / s, 0 * m / s, 0.0);
    EXPECT_EQ(e.energy, row().energy / 2);
    EXPECT_EQ(e.jet_drain_millis, 400);
}

TEST(StepEnergyTest, ALowerShareNeverDrainsMore) {
    PlayerState const prev = agent(row().energy / 2);
    std::int32_t last = -1;
    for (double share : {1.0, 0.75, 0.5, 0.25, 0.0}) {
        std::int32_t const left = stepEnergy(prev, 0, true, 0 * m / s, 0 * m / s, share).energy;
        EXPECT_GE(left, last) << share;
        last = left;
    }
}

TEST(StepShieldTest, NeverDamagedAgentRegeneratesFromTickZero) {
    // The elapsed time is `now - 1 tick` since tick 0; assert that the documented rate yields a
    // whole hitpoint there, so the expectation follows from the header alone.
    double const elapsed = static_cast<double>(k_now_ns - k_physics_tick_ns) * 1e-9;
    ASSERT_GE(shieldRegenRateHpPerSecond(elapsed) * k_tick_s, 1.0);
    PlayerState prev = agent(0);
    prev.live.vitals.shield = 100;
    EXPECT_GT(stepShield(prev, k_now), 100);
}

TEST(StepShieldTest, WithinTheRegenDelayNothingRegenerates) {
    PlayerState prev = agent(0);
    prev.live.vitals.shield = 100;
    // span = now - 1 tick - last_damage = delay - 1 tick: the gate is still closed.
    prev.live.vitals.last_damage = tickFromNanos(k_now_ns - toNanos(k_shield_regen_delay));
    EXPECT_EQ(stepShield(prev, k_now), 100);
    prev.live.vitals.last_damage = tickFromNanos(k_now_ns - k_physics_tick_ns);
    EXPECT_EQ(stepShield(prev, k_now), 100);
}

TEST(StepShieldTest, ClosedGateClampsTheShieldToItsMaximum) {
    PlayerState prev = agent(0);
    prev.live.vitals.shield = k_shield_max_hitpoints + 50;
    prev.live.vitals.last_damage = tickFromNanos(k_now_ns - k_physics_tick_ns);
    EXPECT_EQ(stepShield(prev, k_now), k_shield_max_hitpoints);
}

TEST(StepShieldTest, AfterTheRegenDelayTheShieldGrows) {
    std::int64_t const since_open_ns = 5 * 1'000'000'000LL;
    double const elapsed = static_cast<double>(since_open_ns) * 1e-9;
    ASSERT_GE(shieldRegenRateHpPerSecond(elapsed) * k_tick_s, 1.0);
    PlayerState prev = agent(0);
    prev.live.vitals.shield = 100;
    prev.live.vitals.last_damage =
        tickFromNanos(k_now_ns - k_physics_tick_ns - toNanos(k_shield_regen_delay) - since_open_ns);
    EXPECT_GT(stepShield(prev, k_now), 100);
    EXPECT_LE(stepShield(prev, k_now), k_shield_max_hitpoints);
}

TEST(StepShieldTest, RegenIsCappedAtTheShieldMaximum) {
    PlayerState prev = agent(0);
    prev.live.vitals.shield = k_shield_max_hitpoints - 1;
    EXPECT_EQ(stepShield(prev, tickFromNanos(1'000'000 * k_physics_tick_ns)),
              k_shield_max_hitpoints);
    prev.live.vitals.shield = k_shield_max_hitpoints;
    EXPECT_EQ(stepShield(prev, k_now), k_shield_max_hitpoints);
}

TEST(StepShieldTest, HeldBodiesRegenerateAlike) {
    PlayerState prev = agent(0);
    prev.live.vitals.shield = 100;
    std::int32_t const free = stepShield(prev, k_now);
    prev.live.vitals.spawn_hold_remaining_ns = 10 * k_tick;
    EXPECT_EQ(stepShield(prev, k_now), free);
}

// --- overchargeAfter ---

AgentAction dashAt(std::int64_t tick_ns, std::uint64_t seq = 1) {
    AgentAction a;
    a.kind = ActionKind::k_dash;
    a.tick = tickFromNanos(tick_ns);
    a.seq = seq;
    return a;
}

TEST(OverchargeAfterTest, NoDashDecaysByOneTickFlooredAtZero) {
    AuthoredActions const authored(nullptr, k_now, k_id);
    PlayerState prev = agent(0);
    prev.live.vitals.overcharge_remaining_ns = 5 * k_tick;
    EXPECT_QUANTITY_EQ(overchargeAfter(prev, {}, authored), 4 * k_tick);
    prev.live.vitals.overcharge_remaining_ns = k_tick / 2;
    EXPECT_QUANTITY_EQ(overchargeAfter(prev, {}, authored), 0 * ns);
    prev.live.vitals.overcharge_remaining_ns = 0 * ns;
    EXPECT_QUANTITY_EQ(overchargeAfter(prev, {}, authored), 0 * ns);
}

TEST(OverchargeAfterTest, DecidedDashRaisesToTheSuitDashOvercharge) {
    ASSERT_GT(dashOverchargeNs(k_suit), k_tick);
    AuthoredActions const authored(nullptr, k_now, k_id);
    PlayerState prev = agent(0);
    prev.live.vitals.overcharge_remaining_ns = 2 * k_tick;
    std::vector<AgentAction> const dashes{dashAt(k_now_ns)};
    EXPECT_QUANTITY_EQ(overchargeAfter(prev, dashes, authored), dashOverchargeNs(k_suit));
}

TEST(OverchargeAfterTest, LongerRunningOverchargeIsKept) {
    AuthoredActions const authored(nullptr, k_now, k_id);
    PlayerState prev = agent(0);
    prev.live.vitals.overcharge_remaining_ns = dashOverchargeNs(k_suit) + 10 * k_tick;
    std::vector<AgentAction> const dashes{dashAt(k_now_ns)};
    EXPECT_QUANTITY_EQ(overchargeAfter(prev, dashes, authored),
                       dashOverchargeNs(k_suit) + 9 * k_tick);
}

TEST(OverchargeAfterTest, AppliedInTimeDashRaisesFullyAndLateDashLessItsLag) {
    ASSERT_GT(dashOverchargeNs(k_suit), 3 * k_tick);
    PlayerState const prev = agent(0);
    std::vector<AgentAction> const in_time{dashAt(k_now_ns)};
    AuthoredActions const a1(&in_time, k_now, k_id);
    EXPECT_QUANTITY_EQ(overchargeAfter(prev, in_time, a1), dashOverchargeNs(k_suit));

    std::vector<AgentAction> const late{dashAt(k_now_ns - 2 * k_physics_tick_ns)};
    AuthoredActions const a2(&late, k_now, k_id);
    EXPECT_QUANTITY_EQ(overchargeAfter(prev, late, a2), dashOverchargeNs(k_suit) - 2 * k_tick);
}

// --- stepEnergy: a raised buckler blocks the regen ---

PlayerState withBuckler(std::int32_t energy, bool up) {
    PlayerState p = agent(energy);
    p.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] =
        weapon::WeaponType::k_buckler;
    p.live.melee.deployed = up;
    return p;
}

// Below full by more than a regen tick, and enough left for one dash.
std::int32_t bucklerStart() { return row().energy - regenPerTick() - 1; }

TEST(StepEnergyTest, ARaisedBucklerBlocksTheRegenAndTheDashStillPays) {
    ASSERT_GT(regenPerTick(), 0);
    std::int32_t const start = bucklerStart();
    ASSERT_GE(start, row().dash_energy_cost);
    EnergyTick const up = stepEnergy(withBuckler(start, true), 1, false, 0 * m / s, 0 * m / s);
    EXPECT_EQ(up.energy, start - row().dash_energy_cost);
}

TEST(StepEnergyTest, ALoweredBucklerRegenerates) {
    std::int32_t const start = bucklerStart();
    ASSERT_GE(start, row().dash_energy_cost);
    EnergyTick const up = stepEnergy(withBuckler(start, true), 1, false, 0 * m / s, 0 * m / s);
    EnergyTick const down = stepEnergy(withBuckler(start, false), 1, false, 0 * m / s, 0 * m / s);
    EXPECT_EQ(down.energy, start - row().dash_energy_cost + regenPerTick());
    EXPECT_GT(down.energy, up.energy);
}

TEST(StepEnergyTest, JettingWithTheBucklerUpDrainsAsJettingAlone) {
    std::int32_t const start = row().energy / 2;
    EnergyTick const up = stepEnergy(withBuckler(start, true), 0, true, 0 * m / s, 0 * m / s);
    EnergyTick const down = stepEnergy(withBuckler(start, false), 0, true, 0 * m / s, 0 * m / s);
    EXPECT_EQ(up.energy, down.energy);
    EXPECT_EQ(up.jet_drain_millis, down.jet_drain_millis);
    EXPECT_LT(up.energy, start);
}

// --- stepEnergy: the regen carries its fraction, for every suit ---

constexpr std::int64_t k_ticks_per_second = 1'000'000'000 / k_physics_tick_ns;

PlayerState agentOf(suit::SuitDescription const& suit, std::int32_t energy, std::int32_t owed) {
    PlayerState p = agent(energy);
    p.spawn.suit_type = suit.type;
    p.live.body.jet_drain_millis = owed;
    return p;
}

std::int64_t regenMillisPerTick(suit::SuitDescription const& suit) {
    return std::llround(suit.energy_regen_per_second * k_tick_s * 1000);
}

// What the pool is worth in milli-energy once it has paid what it owes.
std::int64_t netMillis(EnergyTick const& t) {
    return std::int64_t{t.energy} * 1000 - t.jet_drain_millis;
}

EnergyTick idleTick(PlayerState const& prev) {
    return stepEnergy(prev, 0, /*jetting=*/false, 0 * m / s, 0 * m / s);
}

EnergyTick jetTick(PlayerState const& prev, double share = 1.0) {
    return stepEnergy(prev, 0, /*jetting=*/true, 0 * m / s, 0 * m / s, share);
}

void carry(PlayerState& p, EnergyTick const& t) {
    p.live.vitals.energy = t.energy;
    p.live.body.jet_drain_millis = t.jet_drain_millis;
    p.live.body.ski_lock_drain_millis = t.ski_lock_drain_millis;
}

TEST(StepEnergyRemainderTest, ASecondOfIdleTicksFromEmptyGainsTheSuitRate) {
    for (suit::SuitDescription const& suit : suit::k_suits) {
        std::int32_t const expected = std::min(suit.energy, suit.energy_regen_per_second);
        for (std::int32_t owed : {0, 1, 500, 999}) {
            PlayerState p = agentOf(suit, 0, owed);
            for (std::int64_t t = 0; t < k_ticks_per_second; ++t) carry(p, idleTick(p));
            // Exact from a pool that owes nothing, within one unit from one that does.
            EXPECT_NEAR(p.live.vitals.energy, expected, owed == 0 ? 0 : 1)
                << suit.name << " owed " << owed;
        }
    }
}

TEST(StepEnergyRemainderTest, EveryRegeneratingTickBelowTheCapAddsExactlyTheMilliGain) {
    for (suit::SuitDescription const& suit : suit::k_suits) {
        std::int64_t const gain = regenMillisPerTick(suit);
        for (std::int32_t owed : {0, 1, 500, 999}) {
            PlayerState p = agentOf(suit, 0, owed);
            std::int64_t ticks = 0;
            for (EnergyTick e = idleTick(p); e.energy < suit.energy; e = idleTick(p)) {
                ++ticks;
                ASSERT_EQ(netMillis(e), ticks * gain - owed)
                    << suit.name << " owed " << owed << " tick " << ticks;
                carry(p, e);
            }
            EXPECT_GT(ticks, k_ticks_per_second / 2) << suit.name;
        }
    }
}

TEST(StepEnergyRemainderTest, AWholePerTickGainIsAddedWholeAndLeavesTheRemainder) {
    for (suit::SuitDescription const& suit : suit::k_suits) {
        std::int64_t const gain = regenMillisPerTick(suit);
        if (gain % 1000 != 0) continue;
        for (std::int32_t owed : {0, 1, 500, 999}) {
            EnergyTick const e = idleTick(agentOf(suit, suit.energy / 2, owed));
            EXPECT_EQ(e.energy, suit.energy / 2 + gain / 1000) << suit.name << " owed " << owed;
            EXPECT_EQ(e.jet_drain_millis, owed) << suit.name;
        }
    }
}

TEST(StepEnergyRemainderTest, AlternatingJetAndIdleTicksKeepTheSumOfGainsAndDrains) {
    for (suit::SuitDescription const& suit : suit::k_suits) {
        std::int64_t const gain = regenMillisPerTick(suit);
        for (double share : {1.0, 0.37}) {
            std::int64_t const drain =
                std::llround(k_energy_drain_per_second * k_tick_s * 1000 * share);
            PlayerState p = agentOf(suit, suit.energy / 2, 0);
            std::int64_t expected = std::int64_t{p.live.vitals.energy} * 1000;
            int inside = 0;
            for (int t = 0; t < 400; ++t) {
                bool const jetting = t % 2 == 0;
                EnergyTick const e = jetting ? jetTick(p, share) : idleTick(p);
                if (e.energy <= 0 || e.energy >= suit.energy) break;
                expected += jetting ? -drain : gain;
                ASSERT_EQ(netMillis(e), expected) << suit.name << " share " << share << " t " << t;
                carry(p, e);
                ++inside;
            }
            EXPECT_GE(inside, 20) << suit.name << " share " << share << ": the pool left too soon";
        }
    }
}

TEST(StepEnergyRemainderTest, AFullIdlePoolKeepsItsEnergyAndItsRemainder) {
    for (suit::SuitDescription const& suit : suit::k_suits) {
        for (std::int32_t owed : {0, 500}) {
            PlayerState p = agentOf(suit, suit.energy, owed);
            for (std::int64_t t = 0; t < 3 * k_ticks_per_second; ++t) {
                EnergyTick const e = idleTick(p);
                ASSERT_EQ(e.energy, suit.energy) << suit.name << " owed " << owed << " tick " << t;
                ASSERT_EQ(e.jet_drain_millis, owed) << suit.name << " tick " << t;
                carry(p, e);
            }
        }
    }
}

TEST(StepEnergyRemainderTest, BlockedRegenLeavesThePoolAndTheRemainder) {
    for (suit::SuitDescription const& suit : suit::k_suits) {
        ASSERT_GT(thrustAccel(suit.type), 0 * m / s2);
        for (std::int32_t owed : {0, 500}) {
            PlayerState const open = agentOf(suit, suit.energy / 2, owed);
            ASSERT_GT(netMillis(idleTick(open)), std::int64_t{suit.energy / 2} * 1000 - owed)
                << "test setup: the unblocked agent regenerates";

            PlayerState overcharged = open;
            overcharged.live.vitals.overcharge_remaining_ns = 5 * k_tick;
            PlayerState buckler = open;
            buckler.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] =
                weapon::WeaponType::k_buckler;
            buckler.live.melee.deployed = true;
            Speed const wanted{thrustAccel(suit.type) * k_physics_tick};

            for (EnergyTick const& e : {idleTick(overcharged), idleTick(buckler),
                                        stepEnergy(open, 0, false, 0 * m / s, wanted)}) {
                EXPECT_EQ(e.energy, suit.energy / 2) << suit.name << " owed " << owed;
                EXPECT_EQ(e.jet_drain_millis, owed) << suit.name;
            }
        }
    }
}

TEST(StepEnergyRemainderTest, JettingAfterARegenTickStillEmptiesThePoolToExactlyZero) {
    for (suit::SuitDescription const& suit : suit::k_suits) {
        for (std::int32_t owed : {0, 1, 500, 999}) {
            PlayerState p = agentOf(suit, suit.energy / 2, owed);
            carry(p, idleTick(p));
            std::int64_t const ticks_to_empty =
                std::int64_t{p.live.vitals.energy} * 1000 / jetMillisPerTick() + 1;
            for (std::int64_t t = 0; t < ticks_to_empty; ++t) {
                carry(p, jetTick(p));
                ASSERT_GE(p.live.vitals.energy, 0) << suit.name;
            }
            EXPECT_EQ(p.live.vitals.energy, 0) << suit.name << " owed " << owed;
            EXPECT_EQ(jetTick(p).energy, 0) << suit.name;
        }
    }
}

TEST(StepEnergyRemainderTest, EveryRemainderInRangeStaysInRange) {
    for (suit::SuitDescription const& suit : suit::k_suits) {
        for (std::int32_t energy : {0, suit.energy / 2, suit.energy - 1, suit.energy}) {
            for (std::int32_t owed = 0; owed < 1000; ++owed) {
                PlayerState const p = agentOf(suit, energy, owed);
                for (EnergyTick const& e : {idleTick(p), jetTick(p), jetTick(p, 0.37)}) {
                    ASSERT_GE(e.jet_drain_millis, 0) << suit.name << ' ' << energy << ' ' << owed;
                    ASSERT_LT(e.jet_drain_millis, 1000)
                        << suit.name << ' ' << energy << ' ' << owed;
                }
            }
        }
    }
}

}  // namespace
}  // namespace unbound
