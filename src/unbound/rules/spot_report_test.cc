/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/rules/spot_report.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <optional>
#include <string>

#include "src/unbound/rules/speed_class.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/game/player_role.hpp"

// The spot line's words and text, from spot_report.hpp. Armor is given as a share of the suit's
// own maximum (suit::describe), never as a literal hitpoint value.
namespace unbound {
namespace {

using suit::SuitType;

std::int32_t armorAt(SuitType s, std::int32_t percent) {
    return suit::describe(s).armor * percent / 100;
}

constexpr std::int64_t k_250_kmh_mm_s = 69'444;
constexpr std::int64_t k_150_kmh_mm_s = 41'666;

TEST(SpotReportTest, SpeedWordPerClass) {
    EXPECT_EQ(spotSpeedWord(SpeedClass::k_still), "");
    EXPECT_EQ(spotSpeedWord(SpeedClass::k_slow), "slow");
    EXPECT_EQ(spotSpeedWord(SpeedClass::k_fast), "fast");
    EXPECT_EQ(spotSpeedWord(SpeedClass::k_very_fast), "very fast");
    EXPECT_EQ(spotSpeedWord(SpeedClass::k_ludicrous), "ludicrously fast");
}

TEST(SpotReportTest, DamageWordAboveNinetyPercentIsFull) {
    EXPECT_EQ(spotDamageWord(901, 1000), "full");
    EXPECT_EQ(spotDamageWord(1000, 1000), "full");
}

TEST(SpotReportTest, DamageWordAboveTheMaximumIsFull) {
    EXPECT_EQ(spotDamageWord(1500, 1000), "full");
}

TEST(SpotReportTest, DamageWordFromThirtyThreeToNinetyPercentIsEmpty) {
    EXPECT_EQ(spotDamageWord(900, 1000), "");
    EXPECT_EQ(spotDamageWord(500, 1000), "");
    EXPECT_EQ(spotDamageWord(331, 1000), "");
    EXPECT_EQ(spotDamageWord(330, 1000), "");
}

TEST(SpotReportTest, DamageWordFromTenToBelowThirtyThreePercentIsLow) {
    EXPECT_EQ(spotDamageWord(329, 1000), "low");
    EXPECT_EQ(spotDamageWord(101, 1000), "low");
    EXPECT_EQ(spotDamageWord(100, 1000), "low");
}

TEST(SpotReportTest, DamageWordBelowTenPercentIsVeryLow) {
    EXPECT_EQ(spotDamageWord(99, 1000), "very low");
    EXPECT_EQ(spotDamageWord(0, 1000), "very low");
}

TEST(SpotReportTest, TheThreeDocumentedExampleLines) {
    EXPECT_EQ(spotLineText(SpotFacts{.speed_mm_s = 0,
                                     .armor = armorAt(SuitType::k_heavy, 30),
                                     .suit = SuitType::k_heavy,
                                     .role = PlayerRole::k_on_flag,
                                     .where = "North"}),
              "Spotted low Heavy On Flag North");
    EXPECT_EQ(spotLineText(SpotFacts{.speed_mm_s = k_250_kmh_mm_s,
                                     .armor = armorAt(SuitType::k_light, 95),
                                     .suit = SuitType::k_light,
                                     .role = PlayerRole::k_capper,
                                     .where = "South West"}),
              "Spotted very fast full Light Capper South West");
    EXPECT_EQ(spotLineText(SpotFacts{.speed_mm_s = k_150_kmh_mm_s,
                                     .armor = armorAt(SuitType::k_medium, 50),
                                     .suit = SuitType::k_medium,
                                     .role = std::nullopt,
                                     .where = "Center"}),
              "Spotted fast Medium Center");
}

TEST(SpotReportTest, EachSuitSaysItsDisplayName) {
    for (SuitType const s : {SuitType::k_light, SuitType::k_medium, SuitType::k_heavy}) {
        std::string const expected =
            "Spotted " + std::string(suit::describe(s).display_name) + " X";
        EXPECT_EQ(spotLineText(SpotFacts{.armor = armorAt(s, 50), .suit = s, .where = "X"}),
                  expected);
    }
}

TEST(SpotReportTest, NoSpeedAndNoDamageWordLeavesSuitAndWhere) {
    EXPECT_EQ(spotLineText(SpotFacts{.speed_mm_s = 0,
                                     .armor = armorAt(SuitType::k_medium, 50),
                                     .suit = SuitType::k_medium,
                                     .where = "Center"}),
              "Spotted Medium Center");
}

TEST(SpotReportTest, ARoleWithEveryOtherOptionalWordEmpty) {
    EXPECT_EQ(spotLineText(SpotFacts{.speed_mm_s = 0,
                                     .armor = armorAt(SuitType::k_medium, 50),
                                     .suit = SuitType::k_medium,
                                     .role = PlayerRole::k_flex,
                                     .where = ""}),
              "Spotted Medium " + std::string(playerRoleName(PlayerRole::k_flex)));
}

TEST(SpotReportTest, TheLineUsesTheWordsTheWordFunctionsGive) {
    SpotFacts const facts{.speed_mm_s = 90'000,
                          .armor = 0,
                          .suit = SuitType::k_medium,
                          .role = PlayerRole::k_defense,
                          .where = "Here"};
    std::string const expected =
        "Spotted " + std::string(spotSpeedWord(speedClassOf(facts.speed_mm_s))) + " " +
        std::string(spotDamageWord(0, suit::describe(SuitType::k_medium).armor)) + " " +
        std::string(suit::describe(SuitType::k_medium).display_name) + " " +
        std::string(playerRoleName(PlayerRole::k_defense)) + " Here";
    EXPECT_EQ(spotLineText(facts), expected);
}

}  // namespace
}  // namespace unbound
