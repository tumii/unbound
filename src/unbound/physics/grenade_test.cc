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

}  // namespace
}  // namespace unbound
