/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/loadout_notice.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <string>

#include "unbound/common/suit/suit_type.hpp"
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

TEST(LoadoutRefusedTextTest, WrapsTheNameVerbatim) {
    for (std::string const name : {"Sniper", "Heavy Disc Rush", "Row 12", ""}) {
        EXPECT_EQ(loadoutRefusedText(name), "Loadout " + name + " not selectable") << name;
    }
    EXPECT_EQ(loadoutRefusedText(""), "Loadout  not selectable");
}

constexpr suit::SuitType k_every_suit[] = {suit::SuitType::k_light, suit::SuitType::k_medium,
                                           suit::SuitType::k_heavy};

TEST(SuitCapReasonTextTest, AClosedSuitIsDisabledByItsDisplayName) {
    for (suit::SuitType const s : k_every_suit) {
        std::string const d(suit::displayName(s));
        EXPECT_EQ(suitCapReasonText(s, 0, 0, 0), d + " suits are disabled") << d;
        EXPECT_EQ(suitCapReasonText(s, 0, 5, 7), d + " suits are disabled") << "counts ignored";
    }
}

TEST(SuitCapReasonTextTest, ACappedSuitNamesItsShareAndTheCountsAsGiven) {
    struct Case {
        std::size_t cap;
        std::size_t taken;
    };
    for (suit::SuitType const s : k_every_suit) {
        std::string const d(suit::displayName(s));
        for (std::uint8_t const thirds : {std::uint8_t{1}, std::uint8_t{2}}) {
            std::string const share = std::to_string(thirds) + "/3";
            for (Case const c : {Case{2, 2}, Case{0, 0}, Case{12, 105}, Case{1, 0}}) {
                EXPECT_EQ(suitCapReasonText(s, thirds, c.cap, c.taken),
                          d + " is limited to " + share + " of your team (" +
                              std::to_string(c.taken) + " of " + std::to_string(c.cap) + " taken)")
                    << d << " " << share;
            }
        }
    }
}

TEST(SuitCapReasonTextTest, AnUncappedSuitHasNoReason) {
    for (suit::SuitType const s : k_every_suit) {
        EXPECT_TRUE(suitCapReasonText(s, 3, 2, 2).empty());
        EXPECT_TRUE(suitCapReasonText(s, 4, 0, 0).empty());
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
