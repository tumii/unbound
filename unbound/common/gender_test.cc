/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/common/gender.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <limits>
#include <optional>
#include <string_view>

namespace unbound {
namespace {

TEST(GenderNameTest, EachEnumeratorMapsToItsToken) {
    EXPECT_EQ(genderName(Gender::k_male), "male");
    EXPECT_EQ(genderName(Gender::k_female), "female");
}

TEST(GenderFromNameTest, BothTokensRoundTripWithGenderName) {
    for (Gender const g : {Gender::k_male, Gender::k_female}) {
        EXPECT_EQ(genderFromName(genderName(g)), std::optional<Gender>{g});
    }
}

TEST(GenderFromNameTest, EveryOtherTextIsNullopt) {
    for (std::string_view const text : {"", "Male", "FEMALE", "f", " female", "female ", "other"}) {
        EXPECT_EQ(genderFromName(text), std::nullopt) << '"' << text << '"';
    }
}

TEST(BotGenderTest, OddIdsAreFemaleAndEvenIdsMaleAcrossTheRange) {
    constexpr std::uint64_t k_max = std::numeric_limits<std::uint64_t>::max();
    EXPECT_EQ(botGender(0), Gender::k_male);
    EXPECT_EQ(botGender(1), Gender::k_female);
    EXPECT_EQ(botGender(2), Gender::k_male);
    EXPECT_EQ(botGender(k_max), Gender::k_female);
    EXPECT_EQ(botGender(k_max - 1), Gender::k_male);
}

}  // namespace
}  // namespace unbound
