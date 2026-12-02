/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/server/bot_roster.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <vector>

#include "unbound/common/suit/suit_type.hpp"

// server/bot_roster.hpp's contract: the unsuited suit rotation and the config seed.
namespace unbound {
namespace {

TEST(RotatedBotSuitTest, RotatesLightMediumHeavyStartingWithLight) {
    EXPECT_EQ(rotatedBotSuit(0), suit::SuitType::k_light);
    EXPECT_EQ(rotatedBotSuit(1), suit::SuitType::k_medium);
    EXPECT_EQ(rotatedBotSuit(2), suit::SuitType::k_heavy);
    EXPECT_EQ(rotatedBotSuit(3), suit::SuitType::k_light);
    EXPECT_EQ(rotatedBotSuit(4), suit::SuitType::k_medium);
}

TEST(SeedBotRosterTest, ZeroOrNegativeCountIsEmpty) {
    EXPECT_TRUE(seedBotRoster(0, 1, 100).empty());
    EXPECT_TRUE(seedBotRoster(-3, 1, 100).empty());
}

TEST(SeedBotRosterTest, ConsecutiveIdsOneTeamRotatingSuits) {
    std::vector<BotEntry> const roster = seedBotRoster(5, 2, 40);
    ASSERT_EQ(roster.size(), 5u);
    for (std::size_t i = 0; i < roster.size(); ++i) {
        EXPECT_EQ(roster[i].agent_id, 40u + i);
        EXPECT_EQ(roster[i].team, 2);
        EXPECT_EQ(roster[i].suit, rotatedBotSuit(i));
    }
}

}  // namespace
}  // namespace unbound
