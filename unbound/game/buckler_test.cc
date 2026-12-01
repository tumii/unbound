/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// buckler.hpp's bucklerBlock and bucklerDrainSince, over the classes their \detail names, and the
// buckler row's melee numbers (damage.hpp's meleeHitArmorDamage). Every expectation is written in
// k_buckler_energy_per_hitpoint / k_buckler_drain_per_second, never their values.
#include "unbound/game/buckler.hpp"

#include <gtest/gtest.h>

#include <cstdint>

#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/damage.hpp"

namespace unbound {
namespace {

constexpr std::int32_t k_k = k_buckler_energy_per_hitpoint;
// The 10 ms tick bucklerDrainSince's \detail is stated for.
constexpr NanosecondI64 k_tick = 10'000'000 * ns;
constexpr NanosecondI64 k_second = 1'000'000'000 * ns;

// The relations bucklerBlock's \detail promises on every input.
void expectRelations(std::int32_t damage, std::int32_t energy) {
    BucklerBlock const b = bucklerBlock(damage, energy);
    EXPECT_EQ(b.energy_spent, b.absorbed * k_k) << damage << " " << energy;
    EXPECT_LE(b.energy_spent, energy) << damage << " " << energy;
    EXPECT_LE(b.absorbed, damage) << damage << " " << energy;
    EXPECT_GE(b.absorbed, 0) << damage << " " << energy;
}

TEST(BucklerBlockTest, ZeroDamageAbsorbsAndSpendsNothing) {
    for (std::int32_t const energy : {0, 1, k_k, 1000 * k_k}) {
        BucklerBlock const b = bucklerBlock(0, energy);
        EXPECT_EQ(b.absorbed, 0) << energy;
        EXPECT_EQ(b.energy_spent, 0) << energy;
        expectRelations(0, energy);
    }
}

TEST(BucklerBlockTest, NoEnergyAbsorbsNothing) {
    BucklerBlock const b = bucklerBlock(50, 0);
    EXPECT_EQ(b.absorbed, 0);
    EXPECT_EQ(b.energy_spent, 0);
    expectRelations(50, 0);
}

TEST(BucklerBlockTest, EnergyBelowOneHitpointsCostAbsorbsNothing) {
    static_assert(k_k > 1, "the class energy == 1 is below one hitpoint's cost");
    BucklerBlock const b = bucklerBlock(50, 1);
    EXPECT_EQ(b.absorbed, 0);
    EXPECT_EQ(b.energy_spent, 0);
    expectRelations(50, 1);
}

TEST(BucklerBlockTest, EnergyExactlyTheWholeHitsCostAbsorbsAllAndSpendsAll) {
    constexpr std::int32_t k_damage = 37;
    BucklerBlock const b = bucklerBlock(k_damage, k_damage * k_k);
    EXPECT_EQ(b.absorbed, k_damage);
    EXPECT_EQ(b.energy_spent, k_damage * k_k);
    expectRelations(k_damage, k_damage * k_k);
}

TEST(BucklerBlockTest, OneEnergyUnitShortLetsOneHitpointThroughAndLeavesOneUnit) {
    constexpr std::int32_t k_damage = 37;
    constexpr std::int32_t k_energy = k_damage * k_k - 1;
    BucklerBlock const b = bucklerBlock(k_damage, k_energy);
    EXPECT_EQ(b.absorbed, k_damage - 1);
    EXPECT_GT(k_damage - b.absorbed, 0);
    EXPECT_EQ(k_energy - b.energy_spent, k_k - 1);
    EXPECT_LT(k_energy - b.energy_spent, k_k);
    expectRelations(k_damage, k_energy);
}

TEST(BucklerBlockTest, FarMoreEnergyAbsorbsTheWholeHitAndSpendsOnlyItsCost) {
    constexpr std::int32_t k_damage = 37;
    BucklerBlock const b = bucklerBlock(k_damage, 1000 * k_damage * k_k);
    EXPECT_EQ(b.absorbed, k_damage);
    EXPECT_EQ(b.energy_spent, k_damage * k_k);
    expectRelations(k_damage, 1000 * k_damage * k_k);
}

TEST(BucklerBlockTest, DamagePassesThroughExactlyWhenEnergyIsShortOfTheWholeCost) {
    for (std::int32_t damage = 0; damage <= 12; ++damage) {
        for (std::int32_t energy = 0; energy <= 30; ++energy) {
            BucklerBlock const b = bucklerBlock(damage, energy);
            EXPECT_EQ(damage - b.absorbed > 0, energy < damage * k_k) << damage << " " << energy;
            if (damage - b.absorbed > 0) EXPECT_LT(energy - b.energy_spent, k_k);
            expectRelations(damage, energy);
        }
    }
}

TEST(BucklerBlockTest, IsConstexpr) {
    constexpr BucklerBlock k_b = bucklerBlock(3, 3 * k_k);
    static_assert(k_b.absorbed == 3);
}

TEST(BucklerDrainSinceTest, NothingAtOrBeforeTheCommitNorOneTickAfter) {
    EXPECT_EQ(bucklerDrainSince(-1 * k_tick), 0);
    EXPECT_EQ(bucklerDrainSince(0 * ns), 0);
    EXPECT_EQ(bucklerDrainSince(k_tick), 0);
}

TEST(BucklerDrainSinceTest, TheFirstUnitFallsOnTheFirstTickWhereTheRateReachesOneUnit) {
    // The first tick n with n * tick * drain_per_second >= 1 s.
    std::int64_t first = 1;
    while (first * toNanos(k_tick) * k_buckler_drain_per_second < toNanos(k_second)) ++first;
    EXPECT_EQ(bucklerDrainSince(first * k_tick), 1);
    EXPECT_EQ(bucklerDrainSince((first - 1) * k_tick), 0);
}

TEST(BucklerDrainSinceTest, IsTheWholeRateAfterOneSecondAndItsMultipleAfterWholeSeconds) {
    EXPECT_EQ(bucklerDrainSince(k_second), k_buckler_drain_per_second);
    for (std::int64_t n = 1; n <= 5; ++n) {
        EXPECT_EQ(bucklerDrainSince(n * k_second), n * k_buckler_drain_per_second) << n;
    }
}

TEST(BucklerDrainSinceTest, TickDrainsAreZeroOrOneNonDecreasingAndSumToTheTotal) {
    std::int64_t sum = 0;
    for (std::int64_t i = 1; i <= 300; ++i) {
        NanosecondI64 const e = i * k_tick;
        std::int64_t const step = bucklerDrainSince(e) - bucklerDrainSince(e - k_tick);
        EXPECT_GE(step, 0) << i;
        EXPECT_LE(step, 1) << i;
        sum += step;
        EXPECT_EQ(sum, bucklerDrainSince(e)) << i;
    }
}

TEST(BucklerDrainSinceTest, IsConstexpr) {
    static_assert(bucklerDrainSince(0 * ns) == 0);
    static_assert(bucklerDrainSince(1'000'000'000 * ns) == k_buckler_drain_per_second);
}

TEST(BucklerConstantsTest, TheSetupTakesTimeAndBlockingAndRaisingCostEnergy) {
    EXPECT_GT(k_buckler_setup, 0 * ns);
    EXPECT_GT(k_buckler_energy_per_hitpoint, 0);
    EXPECT_GT(k_buckler_drain_per_second, 0);
}

TEST(BucklerMeleeTest, AHitWithTheBucklerDealsNoArmorDamage) {
    EXPECT_EQ(meleeHitArmorDamage(weapon::WeaponType::k_buckler), 0);
}

}  // namespace
}  // namespace unbound
