#include "src/unbound/physics/grenade.hpp"

#include <gtest/gtest.h>

namespace unbound {
namespace {

// --- Cardinalities: the wire-decode range check every consumer of these
// enums (sync/serialization) rejects a raw byte at/past. ---

TEST(GrenadeCardinalityTest, ChassisCountIsFive) { EXPECT_EQ(k_grenade_chassis_count, 5u); }

TEST(GrenadeCardinalityTest, PayloadCountIsThree) { EXPECT_EQ(k_grenade_payload_count, 3u); }

// --- grenadeChassisToken / grenadeChassisFromToken: round trip every value,
// per the CSV's five chassis rows. ---

TEST(GrenadeChassisTokenTest, EveryChassisRoundTripsThroughItsToken) {
    for (GrenadeChassis const chassis :
         {GrenadeChassis::k_impact, GrenadeChassis::k_bouncy, GrenadeChassis::k_sticky,
          GrenadeChassis::k_mine, GrenadeChassis::k_ground_mine}) {
        EXPECT_EQ(grenadeChassisFromToken(grenadeChassisToken(chassis)), chassis);
    }
}

// The tokens are what config/loadouts.cfg stores on disk -- the literal
// spelling is part of the wire/config contract, per grenadeChassisToken's own
// doc comment.
TEST(GrenadeChassisTokenTest, TokensAreTheDocumentedLowercaseSpellings) {
    EXPECT_EQ(grenadeChassisToken(GrenadeChassis::k_impact), "impact");
    EXPECT_EQ(grenadeChassisToken(GrenadeChassis::k_bouncy), "bouncy");
    EXPECT_EQ(grenadeChassisToken(GrenadeChassis::k_sticky), "sticky");
    EXPECT_EQ(grenadeChassisToken(GrenadeChassis::k_mine), "mine");
    EXPECT_EQ(grenadeChassisToken(GrenadeChassis::k_ground_mine), "ground_mine");
}

TEST(GrenadeChassisTokenTest, UnrecognizedTokenReadsAsTheDefaultBouncy) {
    EXPECT_EQ(grenadeChassisFromToken("frobnicator"), GrenadeChassis::k_bouncy);
    EXPECT_EQ(grenadeChassisFromToken(""), GrenadeChassis::k_bouncy);
}

// --- grenadePayloadToken / grenadePayloadFromToken: round trip both values. ---

TEST(GrenadePayloadTokenTest, EveryPayloadRoundTripsThroughItsToken) {
    for (GrenadePayload const payload :
         {GrenadePayload::k_explosive, GrenadePayload::k_kinetic, GrenadePayload::k_shock}) {
        EXPECT_EQ(grenadePayloadFromToken(grenadePayloadToken(payload)), payload);
    }
}

TEST(GrenadePayloadTokenTest, TokensAreTheDocumentedLowercaseSpellings) {
    EXPECT_EQ(grenadePayloadToken(GrenadePayload::k_explosive), "explosive");
    EXPECT_EQ(grenadePayloadToken(GrenadePayload::k_kinetic), "kinetic");
    EXPECT_EQ(grenadePayloadToken(GrenadePayload::k_shock), "shock");
}

TEST(GrenadePayloadTokenTest, UnrecognizedTokenReadsAsTheDefaultExplosive) {
    EXPECT_EQ(grenadePayloadFromToken("frobnicator"), GrenadePayload::k_explosive);
    EXPECT_EQ(grenadePayloadFromToken(""), GrenadePayload::k_explosive);
}

// --- GrenadeSpec's own default: {bouncy, explosive}, today's plain grenade. ---

TEST(GrenadeSpecTest, DefaultConstructedIsBouncyExplosive) {
    GrenadeSpec const spec;
    EXPECT_EQ(spec.chassis, GrenadeChassis::k_bouncy);
    EXPECT_EQ(spec.payload, GrenadePayload::k_explosive);
}

// --- kineticImpulsePercent (PLAN-night1-launcher-kinetic): the blast push, as
// Explosion::impulse_percent, of a kinetic grenade round -- thrown is always 200; fired is
// min(200, floor(100 * k_fired_kinetic_push_cap_vs_disc * disc_peak / grenade_peak)). Synthetic
// peaks throughout, never the real weapon table, so these stay independent of whatever today's
// yield numbers happen to make the flat 200 cap do. The precondition violation (grenade_peak == 0)
// is undefined and not tested. ---

TEST(KineticImpulsePercentTest, ThrownIsAlwaysTwoHundredRegardlessOfThePeaks) {
    EXPECT_EQ(kineticImpulsePercent(/*thrown=*/true, 100.0, 1000.0), 200);
    EXPECT_EQ(kineticImpulsePercent(/*thrown=*/true, 1000.0, 1.0), 200);
    EXPECT_EQ(kineticImpulsePercent(/*thrown=*/true, 0.0, 1.0), 200);
    EXPECT_EQ(kineticImpulsePercent(/*thrown=*/true, 1.0, 1.0), 200);
}

// A ratio small enough that the flat 200 cap never binds: the result is exactly the documented
// formula, computed here from the exported constant -- never a bare literal percent.
TEST(KineticImpulsePercentTest, FiredWithASmallRatioIsTheDocumentedProportionalValue) {
    double const disc_peak = 100.0;
    double const grenade_peak = 1000.0;
    double const raw_percent = 100.0 * k_fired_kinetic_push_cap_vs_disc * disc_peak / grenade_peak;
    ASSERT_LT(raw_percent, 200.0) << "test setup: the flat cap must not bind here";
    auto const expected = static_cast<std::uint8_t>(raw_percent);
    EXPECT_EQ(kineticImpulsePercent(/*thrown=*/false, disc_peak, grenade_peak), expected);
}

// A ratio large enough that floor(100 * cap * disc_peak / grenade_peak) alone would exceed 200 --
// the result is clamped there instead.
TEST(KineticImpulsePercentTest, FiredWithALargeRatioCapsAtTwoHundred) {
    double const disc_peak = 1000.0;
    double const grenade_peak = 1.0;
    double const raw_percent = 100.0 * k_fired_kinetic_push_cap_vs_disc * disc_peak / grenade_peak;
    ASSERT_GT(raw_percent, 200.0) << "test setup: the flat cap must actually bind here";
    EXPECT_EQ(kineticImpulsePercent(/*thrown=*/false, disc_peak, grenade_peak), 200);
}

// The boundary where the raw percent lands exactly on an integer (100 here, below the flat cap):
// truncation towards zero must not shave a whole unit off a value that is already exact.
TEST(KineticImpulsePercentTest, FiredBoundaryWhereTheFloorLandsExactlyOnAnInteger) {
    double const disc_peak = 1000.0;
    double const grenade_peak = 666.0;
    double const raw_percent = 100.0 * k_fired_kinetic_push_cap_vs_disc * disc_peak / grenade_peak;
    auto const expected = static_cast<std::uint8_t>(raw_percent);
    ASSERT_EQ(expected, 100) << "test setup: the ratio must be chosen so the floor lands exactly "
                                "on an integer";
    EXPECT_EQ(kineticImpulsePercent(/*thrown=*/false, disc_peak, grenade_peak), expected);
}

}  // namespace
}  // namespace unbound
