/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/chat_rate.hpp"

#include <gtest/gtest.h>

#include <cstdint>

namespace unbound {
namespace {

constexpr std::int64_t k_t0 = 5'000'000'000;

// A state whose first line was accepted at k_t0.
ChatCooldown afterFirstLine() {
    ChatCooldown s;
    EXPECT_TRUE(tryChatLine(s, k_t0));
    return s;
}

TEST(ChatRateTest, FirstLineIsAcceptedAndStartsTheBaseSilence) {
    ChatCooldown s;
    EXPECT_TRUE(tryChatLine(s, k_t0));
    ASSERT_TRUE(s.last_line_ns.has_value());
    EXPECT_EQ(*s.last_line_ns, k_t0);
    EXPECT_EQ(s.cooldown_ns, k_chat_base_cooldown_ns);
}

TEST(ChatRateTest, LineInsideTheSilenceIsRefusedAndLeavesStateUnchanged) {
    ChatCooldown s = afterFirstLine();
    std::int64_t const c = s.cooldown_ns;
    EXPECT_FALSE(tryChatLine(s, k_t0 + c - 1));
    EXPECT_EQ(*s.last_line_ns, k_t0);
    EXPECT_EQ(s.cooldown_ns, c);
}

TEST(ChatRateTest, LineAtTheEndOfTheSilenceIsAcceptedAndDoublesTheSilence) {
    ChatCooldown s = afterFirstLine();
    std::int64_t const c = s.cooldown_ns;
    EXPECT_TRUE(tryChatLine(s, k_t0 + c));
    EXPECT_EQ(*s.last_line_ns, k_t0 + c);
    EXPECT_EQ(s.cooldown_ns, 2 * c);
}

TEST(ChatRateTest, LineAtTheLastNanosecondOfTheWindowDoubles) {
    ChatCooldown s = afterFirstLine();
    std::int64_t const c = s.cooldown_ns;
    EXPECT_TRUE(tryChatLine(s, k_t0 + 2 * c - 1));
    EXPECT_EQ(s.cooldown_ns, 2 * c);
    EXPECT_EQ(*s.last_line_ns, k_t0 + 2 * c - 1);
}

TEST(ChatRateTest, LineAfterTheWindowLapsedResetsToBase) {
    ChatCooldown s = afterFirstLine();
    ASSERT_TRUE(tryChatLine(s, k_t0 + s.cooldown_ns));  // doubled
    std::int64_t const last = *s.last_line_ns;
    std::int64_t const c = s.cooldown_ns;
    ASSERT_GT(c, k_chat_base_cooldown_ns);
    EXPECT_TRUE(tryChatLine(s, last + 2 * c));
    EXPECT_EQ(s.cooldown_ns, k_chat_base_cooldown_ns);
    EXPECT_EQ(*s.last_line_ns, last + 2 * c);
}

TEST(ChatRateTest, ToleranceShortensTheSilenceByExactlyItself) {
    std::int64_t const t = k_chat_server_tolerance_ns;
    {
        ChatCooldown s = afterFirstLine();
        EXPECT_TRUE(tryChatLine(s, k_t0 + s.cooldown_ns - t, t));
    }
    {
        ChatCooldown s = afterFirstLine();
        ChatCooldown const before = s;
        EXPECT_FALSE(tryChatLine(s, k_t0 + s.cooldown_ns - t - 1, t));
        EXPECT_EQ(s.last_line_ns, before.last_line_ns);
        EXPECT_EQ(s.cooldown_ns, before.cooldown_ns);
    }
}

TEST(ChatRateTest, RepeatedWindowSendsCapAtTheMaximumSilence) {
    ChatCooldown s = afterFirstLine();
    for (int i = 0; i < 64; ++i) {
        std::int64_t const next = *s.last_line_ns + s.cooldown_ns;
        ASSERT_TRUE(tryChatLine(s, next));
        EXPECT_LE(s.cooldown_ns, k_chat_max_cooldown_ns);
    }
    EXPECT_EQ(s.cooldown_ns, k_chat_max_cooldown_ns);
    ASSERT_TRUE(tryChatLine(s, *s.last_line_ns + s.cooldown_ns));
    EXPECT_EQ(s.cooldown_ns, k_chat_max_cooldown_ns);
}

TEST(ChatRateTest, ClockBeforeTheLastLineIsRefused) {
    ChatCooldown s = afterFirstLine();
    ChatCooldown const before = s;
    EXPECT_FALSE(tryChatLine(s, k_t0 - 1));
    EXPECT_EQ(s.last_line_ns, before.last_line_ns);
    EXPECT_EQ(s.cooldown_ns, before.cooldown_ns);
}

TEST(ChatRateTest, RemainingIsZeroInitiallyAndCountsDownTheSilence) {
    ChatCooldown s;
    EXPECT_EQ(chatCooldownRemainingNs(s, k_t0), 0);
    ASSERT_TRUE(tryChatLine(s, k_t0));
    std::int64_t const c = s.cooldown_ns;
    EXPECT_EQ(chatCooldownRemainingNs(s, k_t0), c);
    EXPECT_EQ(chatCooldownRemainingNs(s, k_t0 + c - 1), 1);
    EXPECT_EQ(chatCooldownRemainingNs(s, k_t0 + c), 0);
    EXPECT_EQ(chatCooldownRemainingNs(s, k_t0 + 3 * c), 0);
}

}  // namespace
}  // namespace unbound
