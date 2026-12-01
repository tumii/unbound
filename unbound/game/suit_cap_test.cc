/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/game/suit_cap.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>

#include "unbound/common/suit/suit_type.hpp"
#include "unbound/game/game_mode.hpp"

namespace unbound {
namespace {

constexpr std::array<std::size_t, 7> k_sizes{0, 1, 2, 3, 4, 6, 7};

TEST(SuitCapTest, IsTheCeilingOfTheTeamShareInThirds) {
    for (std::uint8_t thirds = 0; thirds <= 3; ++thirds) {
        for (std::size_t const n : k_sizes) {
            std::size_t const cap = suitCap(thirds, n);
            // ceil(n * thirds / 3): the smallest c with 3c >= n * thirds.
            EXPECT_GE(cap * 3, n * thirds) << int{thirds} << " " << n;
            if (cap > 0) {
                EXPECT_LT((cap - 1) * 3, n * thirds) << int{thirds} << " " << n;
            }
        }
    }
}

TEST(SuitCapTest, ZeroThirdsAllowsNobodyAndThreeThirdsTheWholeTeam) {
    for (std::size_t const n : k_sizes) {
        EXPECT_EQ(suitCap(0, n), 0U);
        EXPECT_EQ(suitCap(k_suit_cap_unlimited, n), n);
    }
}

TEST(SuitCapTest, AnEmptyTeamFieldsNobody) {
    for (std::uint8_t thirds = 0; thirds <= 3; ++thirds) {
        EXPECT_EQ(suitCap(thirds, 0), 0U);
    }
}

TEST(SuitCapTest, CapGrowsWithTeamSizeAndThirds) {
    for (std::uint8_t thirds = 0; thirds <= 3; ++thirds) {
        for (std::size_t n = 0; n < 8; ++n) {
            EXPECT_LE(suitCap(thirds, n), suitCap(thirds, n + 1));
            if (thirds < 3) {
                EXPECT_LE(suitCap(thirds, n), suitCap(static_cast<std::uint8_t>(thirds + 1), n));
            }
        }
    }
}

TEST(SuitCapTest, DraftExamplesOneVersusOneAndFourVersusFour) {
    // 1v1: any non-zero share admits the lone player.
    EXPECT_EQ(suitCap(1, 1), 1U);
    EXPECT_EQ(suitCap(2, 1), 1U);
    // 4v4: one third -> 2, two thirds -> 3.
    EXPECT_EQ(suitCap(1, 4), 2U);
    EXPECT_EQ(suitCap(2, 4), 3U);
}

TEST(SuitCapAllowsTest, AllowsBelowTheCapAndRefusesAtIt) {
    for (std::uint8_t thirds = 0; thirds <= 3; ++thirds) {
        for (std::size_t const n : k_sizes) {
            std::size_t const cap = suitCap(thirds, n);
            if (cap > 0) {
                EXPECT_TRUE(suitCapAllows(thirds, n, cap - 1)) << int{thirds} << " " << n;
            }
            EXPECT_FALSE(suitCapAllows(thirds, n, cap)) << int{thirds} << " " << n;
        }
    }
}

TEST(SuitCapPresetTest, DuelIsMediumOnly) {
    auto const caps = rulesFor(ModeKind::k_duel).suit_cap_thirds;
    EXPECT_EQ(caps[static_cast<std::size_t>(suit::SuitType::k_light)], 0);
    EXPECT_EQ(caps[static_cast<std::size_t>(suit::SuitType::k_medium)], k_suit_cap_unlimited);
    EXPECT_EQ(caps[static_cast<std::size_t>(suit::SuitType::k_heavy)], 0);
}

TEST(SuitCapPresetTest, TdmCapsHeavyTighterThanMediumAndLeavesLightOpen) {
    auto const caps = rulesFor(ModeKind::k_tdm).suit_cap_thirds;
    EXPECT_EQ(caps[static_cast<std::size_t>(suit::SuitType::k_light)], 3);
    EXPECT_EQ(caps[static_cast<std::size_t>(suit::SuitType::k_medium)], 2);
    EXPECT_EQ(caps[static_cast<std::size_t>(suit::SuitType::k_heavy)], 1);
}

TEST(SuitCapPresetTest, RoamIsUncapped) {
    for (std::uint8_t const t : rulesFor(ModeKind::k_roam).suit_cap_thirds) {
        EXPECT_EQ(t, k_suit_cap_unlimited);
    }
}

}  // namespace
}  // namespace unbound
