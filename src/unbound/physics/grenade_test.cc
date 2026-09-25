#include "src/unbound/physics/grenade.hpp"

#include <gtest/gtest.h>

namespace unbound {
namespace {

// --- Cardinalities: the wire-decode range check every consumer of these
// enums (sync/serialization) rejects a raw byte at/past. ---

TEST(GrenadeBehaviorTest, ArmGrenadesHaveTheFiveChassisBehaviors) {
    EXPECT_EQ(k_grenade_behaviors.size(), 5u);
    EXPECT_FALSE(isGrenadeBehavior(weapon::ImpactBehavior::k_none));
}

TEST(GrenadePayloadTest, ArmGrenadesCarryExplosiveImpulseOrShock) {
    EXPECT_EQ(k_grenade_payloads.size(), 3u);
    EXPECT_TRUE(isGrenadePayload(weapon::PayloadType::k_explosive));
    EXPECT_TRUE(isGrenadePayload(weapon::PayloadType::k_impulse));
    EXPECT_TRUE(isGrenadePayload(weapon::PayloadType::k_shock));
    EXPECT_FALSE(isGrenadePayload(weapon::PayloadType::k_none));
    EXPECT_FALSE(isGrenadePayload(weapon::PayloadType::k_kinetic));
}

// --- weapon::name / grenadeBehaviorFromName: round trip every value,
// per the CSV's five chassis rows. ---

TEST(GrenadeChassisTokenTest, EveryChassisRoundTripsThroughItsToken) {
    for (weapon::ImpactBehavior const chassis :
         {weapon::ImpactBehavior::k_impact, weapon::ImpactBehavior::k_bouncy,
          weapon::ImpactBehavior::k_sticky, weapon::ImpactBehavior::k_hover,
          weapon::ImpactBehavior::k_placed}) {
        EXPECT_EQ(grenadeBehaviorFromName(weapon::name(chassis)), chassis);
    }
}

// The tokens are what config/loadouts.cfg stores on disk -- the literal
// spelling is part of the wire/config contract, per grenadeChassisToken's own
// doc comment.
TEST(GrenadeChassisTokenTest, TokensAreTheDocumentedLowercaseSpellings) {
    EXPECT_EQ(weapon::name(weapon::ImpactBehavior::k_impact), "impact");
    EXPECT_EQ(weapon::name(weapon::ImpactBehavior::k_bouncy), "bouncy");
    EXPECT_EQ(weapon::name(weapon::ImpactBehavior::k_sticky), "sticky");
    EXPECT_EQ(weapon::name(weapon::ImpactBehavior::k_hover), "mine");
    EXPECT_EQ(weapon::name(weapon::ImpactBehavior::k_placed), "ground_mine");
}

TEST(GrenadeChassisTokenTest, UnrecognizedTokenReadsAsTheDefaultBouncy) {
    EXPECT_EQ(grenadeBehaviorFromName("frobnicator"), weapon::ImpactBehavior::k_bouncy);
    EXPECT_EQ(grenadeBehaviorFromName(""), weapon::ImpactBehavior::k_bouncy);
}

// --- weapon::name / grenadePayloadFromName: round trip every grenade payload. ---

TEST(GrenadePayloadTokenTest, EveryPayloadRoundTripsThroughItsToken) {
    for (weapon::PayloadType const payload : k_grenade_payloads) {
        EXPECT_EQ(grenadePayloadFromName(weapon::name(payload)), payload);
    }
}

TEST(GrenadePayloadTokenTest, TokensAreTheDocumentedLowercaseSpellings) {
    EXPECT_EQ(weapon::name(weapon::PayloadType::k_explosive), "explosive");
    EXPECT_EQ(weapon::name(weapon::PayloadType::k_impulse), "impulse");
    EXPECT_EQ(weapon::name(weapon::PayloadType::k_shock), "shock");
}

TEST(GrenadePayloadTokenTest, UnrecognizedTokenReadsAsTheDefaultExplosive) {
    EXPECT_EQ(grenadePayloadFromName("frobnicator"), weapon::PayloadType::k_explosive);
    EXPECT_EQ(grenadePayloadFromName(""), weapon::PayloadType::k_explosive);
    // a real payload that no grenade carries reads as the default too
    EXPECT_EQ(grenadePayloadFromName("kinetic"), weapon::PayloadType::k_explosive);
}

// --- GrenadeSpec's own default: {bouncy, explosive}, today's plain grenade. ---

TEST(GrenadeSpecTest, DefaultConstructedIsBouncyExplosive) {
    GrenadeSpec const spec;
    EXPECT_EQ(spec.chassis, weapon::ImpactBehavior::k_bouncy);
    EXPECT_EQ(spec.payload, weapon::PayloadType::k_explosive);
}

}  // namespace
}  // namespace unbound
