/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "gtest/gtest.h"
#include "src/unbound/shell/session_datums.hpp"
#include "unbound/common/gender.hpp"

namespace unbound {
namespace {

PlayerIdentity sample() {
    PlayerIdentity identity;
    identity.name = "pilot";
    identity.color_r = 1;
    identity.color_g = 2;
    identity.color_b = 3;
    identity.effect_r = 4;
    identity.effect_g = 5;
    identity.effect_b = 6;
    identity.uid = 77;
    identity.gender = Gender::k_female;
    return identity;
}

TEST(PlayerIdentityTest, DefaultGenderIsMale) {
    EXPECT_EQ(PlayerIdentity{}.gender, Gender::k_male);
}

TEST(PlayerIdentityTest, IdentitiesWithEqualMembersAreEqual) {
    EXPECT_TRUE(sample() == sample());
    EXPECT_FALSE(sample() != sample());
}

TEST(PlayerIdentityTest, OnlyTheGenderDifferingMakesThemUnequal) {
    PlayerIdentity other = sample();
    other.gender = Gender::k_male;
    EXPECT_NE(sample(), other);
}

TEST(PlayerIdentityTest, OnlyTheUidDifferingMakesThemUnequal) {
    PlayerIdentity other = sample();
    other.uid = 78;
    EXPECT_NE(sample(), other);
}

}  // namespace
}  // namespace unbound
