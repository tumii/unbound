#include "src/unbound/shell/loadout_notice.hpp"

#include <gtest/gtest.h>

#include <string>

#include "unbound/common/suit/suits.hpp"

// The saved-loadout pick notice's text and its opacity over
// time. Hold and fade are read from the header's constants, never pinned.
namespace unbound::app {
namespace {

constexpr double k_hold = k_loadout_notice_hold_s;
constexpr double k_fade = k_loadout_notice_fade_s;

TEST(LoadoutSelectedTextTest, WrapsTheNameVerbatim) {
    for (std::string const name : {"Sniper", "Heavy Disc Rush", ""}) {
        EXPECT_EQ(loadoutSelectedText(name), "Loadout " + name + " selected") << name;
    }
}

TEST(LoadoutNoticeAlphaTest, IsFullyOpaqueFromThePickThroughTheEndOfTheHold) {
    EXPECT_FLOAT_EQ(loadoutNoticeAlpha(0.0), 1.0F);
    EXPECT_FLOAT_EQ(loadoutNoticeAlpha(k_hold / 2.0), 1.0F);
    EXPECT_FLOAT_EQ(loadoutNoticeAlpha(k_hold), 1.0F);
}

TEST(LoadoutNoticeAlphaTest, FadesLinearlyInsideTheFade) {
    for (double const f : {0.1, 0.25, 0.5, 0.9}) {
        double const age = k_hold + f * k_fade;
        float const alpha = loadoutNoticeAlpha(age);
        EXPECT_GT(alpha, 0.0F) << f;
        EXPECT_LT(alpha, 1.0F) << f;
        EXPECT_NEAR(alpha, 1.0 - (age - k_hold) / k_fade, 1e-6) << f;
    }
}

TEST(LoadoutNoticeAlphaTest, IsZeroAtTheEndOfTheFadeAndBeyond) {
    EXPECT_FLOAT_EQ(loadoutNoticeAlpha(k_hold + k_fade), 0.0F);
    EXPECT_FLOAT_EQ(loadoutNoticeAlpha(k_hold + k_fade + 0.5), 0.0F);
    EXPECT_FLOAT_EQ(loadoutNoticeAlpha(10.0 * (k_hold + k_fade)), 0.0F);
}

TEST(LoadoutNoticeAlphaTest, IsMonotonicNonIncreasingAndInTheUnitInterval) {
    double const end = 1.5 * (k_hold + k_fade);
    float previous = loadoutNoticeAlpha(0.0);
    for (int i = 1; i <= 300; ++i) {
        float const alpha = loadoutNoticeAlpha(end * i / 300.0);
        EXPECT_LE(alpha, previous) << i;
        EXPECT_GE(alpha, 0.0F) << i;
        EXPECT_LE(alpha, 1.0F) << i;
        previous = alpha;
    }
}

TEST(SuitFullTextTest, NamesTheSuitAndYourTeam) {
    EXPECT_EQ(suitFullText(suit::SuitType::k_light), "Light is full on your team");
    EXPECT_EQ(suitFullText(suit::SuitType::k_medium), "Medium is full on your team");
    EXPECT_EQ(suitFullText(suit::SuitType::k_heavy), "Heavy is full on your team");
    for (suit::SuitType const s :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        EXPECT_EQ(suitFullText(s), std::string(suit::displayName(s)) + " is full on your team");
    }
}

}  // namespace
}  // namespace unbound::app
