/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/game/bot_name.hpp"

#include <gtest/gtest.h>

#include "unbound/common/suit/suit_type.hpp"

namespace unbound {
namespace {

TEST(BotDisplayNameTest, OneTokenPerSuit) {
    EXPECT_EQ(botDisplayName(suit::SuitType::k_light), "bot_light");
    EXPECT_EQ(botDisplayName(suit::SuitType::k_medium), "bot_medium");
    EXPECT_EQ(botDisplayName(suit::SuitType::k_heavy), "bot_heavy");
}

TEST(BotDisplayNameTest, UnknownSuitFallsBackToPlainBot) {
    EXPECT_EQ(botDisplayName(suit::SuitType::k_count), "bot");
}

}  // namespace
}  // namespace unbound
