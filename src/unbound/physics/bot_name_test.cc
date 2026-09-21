#include "src/unbound/physics/bot_name.hpp"

#include <gtest/gtest.h>

namespace unbound {
namespace {

TEST(BotDisplayNameTest, OneTokenPerSuit) {
    EXPECT_EQ(botDisplayName(SuitType::k_light), "bot_light");
    EXPECT_EQ(botDisplayName(SuitType::k_medium), "bot_medium");
    EXPECT_EQ(botDisplayName(SuitType::k_heavy), "bot_heavy");
}

TEST(BotDisplayNameTest, UnknownSuitFallsBackToPlainBot) {
    EXPECT_EQ(botDisplayName(static_cast<SuitType>(k_suit_type_count)), "bot");
}

}  // namespace
}  // namespace unbound
