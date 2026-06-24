#include "src/fpsz/physics/suit.hpp"

#include <gtest/gtest.h>

#include <cmath>

#include "src/fpsz/physics/constants.hpp"

namespace fpsz {
namespace {

// --- LightSuit: a regression pin against this prototype's original
// (pre-refactor) ego constants. If any of these ever drift, Light no
// longer matches what shipped before suits existed. ---

TEST(LightSuitTest, MatchesOriginalEgoConstantsExactly) {
    LightSuit const suit;
    EXPECT_EQ(suit.massKg(), 100.0);
    EXPECT_EQ(suit.heightMm(), 1800.0);
    EXPECT_EQ(suit.radiusMm(), 300.0);
    EXPECT_EQ(suit.collisionVolume().radius_mm, 300.0);
    EXPECT_EQ(suit.collisionVolume().segment_length_mm, 1200.0);
    EXPECT_EQ(suit.airDragCoeff(), 2e-6);
    EXPECT_EQ(suit.thrustAccelMmPerSecond2(), 19500.0);
    EXPECT_EQ(suit.runTopSpeedMmPerSecond(), 10000.0);
    EXPECT_EQ(suit.runAccelMmPerSecond2(), 64000.0);
    EXPECT_NEAR(suit.groundFrictionCoeff(), 6.38, 1e-9);
    EXPECT_EQ(suit.skiFrictionCoeff(), 0.01);
    EXPECT_EQ(suit.skiMinSpeedMmPerSecond(), 8000.0);
    EXPECT_EQ(suit.jumpImpulseMmPerSecond(), 4500.0);
    EXPECT_EQ(suit.jumpDirectionalBoostMmPerSecond(), 3000.0);
    EXPECT_EQ(suit.dashDoubleTapWindowNs(), 300'000'000);
    EXPECT_EQ(suit.dashImpulseMmPerSecond(), 4500.0);
    EXPECT_EQ(suit.dashEnergyCost(), 300);
    EXPECT_EQ(suit.energyMax(), 1000);
    EXPECT_EQ(suit.energyDrainPerSecond(), 1000);
    EXPECT_EQ(suit.energyRegenPerSecond(), 500);
    EXPECT_EQ(LightSuit::suitType(), SuitType::k_light);
}

// Stiction is global (constants.hpp), not a suit accessor -- see
// suit.hpp's comment on why -- but still worth pinning against the
// original ego's values here.
TEST(StictionConstantsTest, MatchOriginalEgoConstantsExactly) {
    EXPECT_EQ(k_stiction_speed_mm_per_second, 3000.0);
    EXPECT_EQ(k_stiction_max_decel_mm_per_second2, 20000.0);
}

// --- Medium/Heavy: sanity-check the CSV-sourced values (armors.csv) and
// the documented derivations (radius proportional to height, thrust
// force scaled by thruster count). ---

TEST(MediumSuitTest, MatchesArmorsCsv) {
    MediumSuit const suit;
    EXPECT_EQ(suit.massKg(), 300.0);
    EXPECT_EQ(suit.heightMm(), 2000.0);
    EXPECT_EQ(suit.radiusMm(), 330.0);
    EXPECT_EQ(suit.airDragCoeff(), 4e-6);  // relative air drag: 2x
    EXPECT_EQ(suit.thrustAccelMmPerSecond2(), 13000.0);
    EXPECT_EQ(suit.dashEnergyCost(), 800);
    EXPECT_EQ(suit.energyMax(), 2000);
    EXPECT_EQ(suit.energyRegenPerSecond(), 750);
    EXPECT_EQ(MediumSuit::suitType(), SuitType::k_medium);
}

TEST(HeavySuitTest, MatchesArmorsCsv) {
    HeavySuit const suit;
    EXPECT_EQ(suit.massKg(), 700.0);
    EXPECT_EQ(suit.heightMm(), 2200.0);
    EXPECT_EQ(suit.radiusMm(), 370.0);
    EXPECT_EQ(suit.airDragCoeff(), 8e-6);  // relative air drag: 4x
    EXPECT_NEAR(suit.thrustAccelMmPerSecond2(), 11142.857142857143, 1e-6);
    EXPECT_EQ(suit.dashEnergyCost(), 3200);
    EXPECT_EQ(suit.energyMax(), 4000);
    EXPECT_EQ(suit.energyRegenPerSecond(), 1000);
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
    double const light = LightSuit{}.groundFrictionCoeff();
    double const medium = MediumSuit{}.groundFrictionCoeff();
    double const heavy = HeavySuit{}.groundFrictionCoeff();
    EXPECT_NEAR(light, medium, 0.1);
    EXPECT_NEAR(medium, heavy, 0.1);
}

// --- Runtime SuitType lookups (collisionVolumeForSuit/energyMaxForSuit/
// suitName) must agree with each concrete suit's own accessors -- these
// exist specifically for call sites that have a runtime SuitType but
// not the full templated entity. ---

TEST(CollisionVolumeForSuitTest, MatchesEachSuitsOwnAccessor) {
    EXPECT_EQ(collisionVolumeForSuit(SuitType::k_light).radius_mm,
              LightSuit{}.collisionVolume().radius_mm);
    EXPECT_EQ(collisionVolumeForSuit(SuitType::k_medium).radius_mm,
              MediumSuit{}.collisionVolume().radius_mm);
    EXPECT_EQ(collisionVolumeForSuit(SuitType::k_heavy).radius_mm,
              HeavySuit{}.collisionVolume().radius_mm);
}

TEST(EnergyMaxForSuitTest, MatchesEachSuitsOwnAccessor) {
    EXPECT_EQ(energyMaxForSuit(SuitType::k_light), LightSuit{}.energyMax());
    EXPECT_EQ(energyMaxForSuit(SuitType::k_medium), MediumSuit{}.energyMax());
    EXPECT_EQ(energyMaxForSuit(SuitType::k_heavy), HeavySuit{}.energyMax());
}

TEST(SuitNameTest, ReturnsDistinctNamesForEachSuit) {
    EXPECT_STREQ(suitName(SuitType::k_light), "Light");
    EXPECT_STREQ(suitName(SuitType::k_medium), "Medium");
    EXPECT_STREQ(suitName(SuitType::k_heavy), "Heavy");
}

// --- PhysicsEntity's shared formula (entity.hpp) -- implemented once,
// in terms of airDragCoeff(), not per-suit. ---

TEST(PhysicsEntityTest, AirDragAccelMatchesDirectFormula) {
    LightSuit const suit;
    Vec3d const velocity{3000.0, -1000.0, 500.0};
    double const speed = std::sqrt(dot(velocity, velocity));
    Vec3d const expected = velocity * (-suit.airDragCoeff() * speed);

    Vec3d const actual = suit.airDragAccel(velocity);
    EXPECT_NEAR(actual.x, expected.x, 1e-9);
    EXPECT_NEAR(actual.y, expected.y, 1e-9);
    EXPECT_NEAR(actual.z, expected.z, 1e-9);
}

}  // namespace
}  // namespace fpsz
