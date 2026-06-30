#include "src/fpsz/physics/suit.hpp"

#include <gtest/gtest.h>

#include <cmath>

#include "src/fpsz/physics/constants.hpp"

namespace fpsz {
namespace {

using namespace mp_units::si::unit_symbols;

// --- SuitEntityType: every concrete suit must satisfy the CRTP+concept
// contract movement.hpp/physics_world.hpp constrain their templates on. ---

static_assert(SuitEntityType<LightSuit>);
static_assert(SuitEntityType<MediumSuit>);
static_assert(SuitEntityType<HeavySuit>);

// --- LightSuit: a regression pin against this prototype's original
// (pre-refactor) ego constants. If any of these ever drift, Light no
// longer matches what shipped before suits existed. ---

TEST(LightSuitTest, MatchesOriginalEgoConstantsExactly) {
    LightSuit const suit;
    EXPECT_EQ(suit.mass(), 100.0 * kg);
    EXPECT_EQ(suit.heightMm(), 1800.0);
    EXPECT_EQ(suit.radiusMm(), 300.0);
    EXPECT_EQ(suit.collisionVolume().radius_mm, 300.0);
    EXPECT_EQ(suit.collisionVolume().segment_length_mm, 1200.0);
    EXPECT_EQ(suit.airDragCoeff(), 2e-6 / mm);
    EXPECT_EQ(suit.thrustAccelMmPerSecond2(), 19500.0 * mm / (s * s));
    EXPECT_EQ(suit.runTopSpeed(), 10000.0 * mm / s);
    EXPECT_EQ(suit.runAccelMmPerSecond2(), 64000.0 * mm / (s * s));
    EXPECT_NEAR(suit.groundFrictionCoeff().numerical_value_in(mp_units::one / s), 6.38, 1e-9);
    EXPECT_EQ(suit.skiFrictionCoeff(), 0.01 / s);
    EXPECT_EQ(suit.skiMinSpeed(), 8000.0 * mm / s);
    EXPECT_EQ(suit.jumpImpulseMmPerSecond(), 4500.0 * mm / s);
    EXPECT_EQ(suit.jumpDirectionalBoostMmPerSecond(), 3000.0 * mm / s);
    EXPECT_EQ(suit.dashImpulseMmPerSecond(), 4500.0 * mm / s);
    EXPECT_EQ(suit.dashEnergyCost(), 300);
    EXPECT_EQ(suit.energyMax(), 1000);
    EXPECT_EQ(suit.energyDrainPerSecond(), 1000);
    EXPECT_EQ(suit.energyRegenPerSecond(), 500);
    EXPECT_EQ(suit.armorMax(), 500);
    EXPECT_EQ(LightSuit::suitType(), SuitType::k_light);
}

// Stiction is global (constants.hpp), not a suit accessor -- see
// suit.hpp's comment on why -- but still worth pinning against the
// original ego's values here.
TEST(StictionConstantsTest, MatchOriginalEgoConstantsExactly) {
    EXPECT_EQ(k_stiction_speed_mm_per_second, 3000.0 * mm / s);
    EXPECT_EQ(k_stiction_max_decel_mm_per_second2, 20000.0 * mm / (s * s));
}

// --- Medium/Heavy: sanity-check the CSV-sourced values (armors.csv) and
// the documented derivations (radius proportional to height, thrust
// force scaled by thruster count). ---

TEST(MediumSuitTest, MatchesArmorsCsv) {
    MediumSuit const suit;
    EXPECT_EQ(suit.mass(), 300.0 * kg);
    EXPECT_EQ(suit.heightMm(), 2000.0);
    EXPECT_EQ(suit.radiusMm(), 330.0);
    EXPECT_EQ(suit.airDragCoeff(), 4e-6 / mm);  // relative air drag: 2x
    EXPECT_EQ(suit.thrustAccelMmPerSecond2(), 13000.0 * mm / (s * s));
    EXPECT_EQ(suit.dashEnergyCost(), 800);
    EXPECT_EQ(suit.energyMax(), 2000);
    EXPECT_EQ(suit.energyRegenPerSecond(), 750);
    EXPECT_EQ(suit.armorMax(), 1500);
    EXPECT_EQ(MediumSuit::suitType(), SuitType::k_medium);
}

TEST(HeavySuitTest, MatchesArmorsCsv) {
    HeavySuit const suit;
    EXPECT_EQ(suit.mass(), 700.0 * kg);
    EXPECT_EQ(suit.heightMm(), 2200.0);
    EXPECT_EQ(suit.radiusMm(), 370.0);
    EXPECT_EQ(suit.airDragCoeff(), 8e-6 / mm);  // relative air drag: 4x
    EXPECT_NEAR(suit.thrustAccelMmPerSecond2().numerical_value_in(mm / (s * s)), 11142.857142857143,
                1e-6);
    EXPECT_EQ(suit.dashEnergyCost(), 3200);
    EXPECT_EQ(suit.energyMax(), 4000);
    EXPECT_EQ(suit.energyRegenPerSecond(), 1000);
    EXPECT_EQ(suit.armorMax(), 3500);
    EXPECT_EQ(HeavySuit::suitType(), SuitType::k_heavy);
}

// Heavier suits get *less* acceleration per kg despite more thrusters,
// since mass grows faster (7x) than thruster count (4x) -- the
// confirmed, intentional design choice this refactor was built around.
TEST(SuitTest, ThrustAccelDecreasesWithSuitWeight) {
    EXPECT_GT(LightSuit{}.thrustAccelMmPerSecond2(), MediumSuit{}.thrustAccelMmPerSecond2());
    EXPECT_GT(MediumSuit{}.thrustAccelMmPerSecond2(), HeavySuit{}.thrustAccelMmPerSecond2());
}

// Despite differing drag, the derived ground friction should still let
// every suit cap out around the same ~10 m/s run top speed (drag's
// contribution at that speed is deliberately small) -- this is the
// "generalizable pattern found" payoff of deriving groundFrictionCoeff()
// per-suit instead of copying one suit's number to the others.
TEST(SuitTest, GroundFrictionCoeffStaysCloseAcrossSuitsDespiteDifferingDrag) {
    double const light = LightSuit{}.groundFrictionCoeff().numerical_value_in(mp_units::one / s);
    double const medium = MediumSuit{}.groundFrictionCoeff().numerical_value_in(mp_units::one / s);
    double const heavy = HeavySuit{}.groundFrictionCoeff().numerical_value_in(mp_units::one / s);
    EXPECT_NEAR(light, medium, 0.1);
    EXPECT_NEAR(medium, heavy, 0.1);
}

// --- name(): the one piece of per-suit data with no formula behind it.
// Runtime-SuitType call sites (main.cpp/renderer.cpp) bridge to this and
// the other static accessors with their own small local switch instead of
// a shared suit.hpp helper -- see those files' capsuleForSuitType/
// nameForSuitType. ---

TEST(SuitNameTest, ReturnsDistinctNamesForEachSuit) {
    EXPECT_EQ(LightSuit::name(), "Light");
    EXPECT_EQ(MediumSuit::name(), "Medium");
    EXPECT_EQ(HeavySuit::name(), "Heavy");
}

// --- PhysicsEntity's shared formula (entity.hpp) -- implemented once,
// in terms of airDragCoeff(), not per-suit. ---

TEST(PhysicsEntityTest, AirDragAccelMatchesDirectFormula) {
    LightSuit const suit;
    Vec3<Speed> const velocity{3000.0 * mm / s, -1000.0 * mm / s, 500.0 * mm / s};
    Speed const speed = magnitude(velocity);
    Vec3<Acceleration> const expected = velocity * (-suit.airDragCoeff() * speed);

    Vec3<Acceleration> const actual = airDragAccel(suit, velocity);
    EXPECT_NEAR(actual.x.numerical_value_in(mm / (s * s)),
                expected.x.numerical_value_in(mm / (s * s)), 1e-9);
    EXPECT_NEAR(actual.y.numerical_value_in(mm / (s * s)),
                expected.y.numerical_value_in(mm / (s * s)), 1e-9);
    EXPECT_NEAR(actual.z.numerical_value_in(mm / (s * s)),
                expected.z.numerical_value_in(mm / (s * s)), 1e-9);
}

}  // namespace
}  // namespace fpsz
