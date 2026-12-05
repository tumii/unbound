/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/ui/chat_history.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <initializer_list>
#include <string>

namespace unbound::ui {
namespace {

ChatHistory sentLines(std::initializer_list<char const*> lines) {
    ChatHistory history;
    for (char const* line : lines) recordSentLine(history, line);
    return history;
}

// -- recordSentLine ----------------------------------------------------------------------------

TEST(ChatHistoryTest, AnEmptyLineIsNotRecordedButEndsBrowsing) {
    ChatHistory history = sentLines({"hello"});
    EXPECT_EQ(historyOlder(history, ""), "hello");
    recordSentLine(history, "");
    EXPECT_EQ(history.sent.size(), 1U);
    EXPECT_FALSE(history.browsing.has_value());
}

TEST(ChatHistoryTest, RecordingEndsBrowsingAndBecomesTheNewest) {
    ChatHistory history = sentLines({"a", "b"});
    (void)historyOlder(history, "");
    recordSentLine(history, "c");
    EXPECT_FALSE(history.browsing.has_value());
    EXPECT_EQ(historyOlder(history, ""), "c");
}

TEST(ChatHistoryTest, ADuplicateOfTheNewestLineIsRecorded) {
    ChatHistory history = sentLines({"gg", "gg"});
    ASSERT_EQ(history.sent.size(), 2U);
    EXPECT_EQ(history.sent[0], "gg");
    EXPECT_EQ(history.sent[1], "gg");
}

TEST(ChatHistoryTest, LinesUpToCapacityAreAllKeptOldestFirst) {
    ChatHistory history;
    for (std::size_t i = 0; i + 1 < k_chat_history_capacity; ++i) {
        recordSentLine(history, std::to_string(i));
    }
    EXPECT_EQ(history.sent.size(), k_chat_history_capacity - 1);
    recordSentLine(history, std::to_string(k_chat_history_capacity - 1));
    ASSERT_EQ(history.sent.size(), k_chat_history_capacity);
    EXPECT_EQ(history.sent.front(), "0");
    EXPECT_EQ(history.sent.back(), std::to_string(k_chat_history_capacity - 1));
}

TEST(ChatHistoryTest, OneLineBeyondCapacityDropsTheOldest) {
    ChatHistory history;
    for (std::size_t i = 0; i <= k_chat_history_capacity; ++i) {
        recordSentLine(history, std::to_string(i));
    }
    ASSERT_EQ(history.sent.size(), k_chat_history_capacity);
    EXPECT_EQ(history.sent.front(), "1");
    EXPECT_EQ(history.sent.back(), std::to_string(k_chat_history_capacity));
}

// -- historyOlder / historyNewer ---------------------------------------------------------------

TEST(ChatHistoryTest, UpAndDownOnAnEmptyHistoryKeepTheText) {
    ChatHistory history;
    EXPECT_EQ(historyOlder(history, "draft"), "draft");
    EXPECT_FALSE(history.browsing.has_value());
    EXPECT_EQ(historyNewer(history, "draft"), "draft");
    EXPECT_FALSE(history.browsing.has_value());
}

TEST(ChatHistoryTest, DownWhileEditingKeepsTheText) {
    ChatHistory history = sentLines({"a"});
    EXPECT_EQ(historyNewer(history, "typing"), "typing");
    EXPECT_FALSE(history.browsing.has_value());
}

TEST(ChatHistoryTest, OneLineUpStaysAndDownReturnsTheDraft) {
    ChatHistory history = sentLines({"only"});
    EXPECT_EQ(historyOlder(history, "wip"), "only");
    EXPECT_EQ(historyOlder(history, "only"), "only");
    EXPECT_EQ(historyNewer(history, "only"), "wip");
    EXPECT_FALSE(history.browsing.has_value());
}

TEST(ChatHistoryTest, UpWalksBackwardsAndStaysOnTheOldest) {
    ChatHistory history = sentLines({"hello", "/list maps", "/help"});
    EXPECT_EQ(historyOlder(history, ""), "/help");
    EXPECT_EQ(historyOlder(history, "/help"), "/list maps");
    EXPECT_EQ(historyOlder(history, "/list maps"), "hello");
    EXPECT_EQ(historyOlder(history, "hello"), "hello");
}

TEST(ChatHistoryTest, DownWalksForwardsThenReturnsTheEmptyDraft) {
    ChatHistory history = sentLines({"hello", "/list maps", "/help"});
    (void)historyOlder(history, "");
    (void)historyOlder(history, "/help");
    (void)historyOlder(history, "/list maps");
    EXPECT_EQ(historyNewer(history, "hello"), "/list maps");
    EXPECT_EQ(historyNewer(history, "/list maps"), "/help");
    EXPECT_EQ(historyNewer(history, "/help"), "");
    EXPECT_FALSE(history.browsing.has_value());
}

TEST(ChatHistoryTest, DownPastTheNewestReturnsTheExactNonEmptyDraft) {
    ChatHistory history = sentLines({"a", "b"});
    EXPECT_EQ(historyOlder(history, "  abc "), "b");
    EXPECT_EQ(historyNewer(history, "b"), "  abc ");
}

TEST(ChatHistoryTest, AnEditedRecalledLineIsNotStored) {
    ChatHistory history = sentLines({"a", "b"});
    (void)historyOlder(history, "");
    EXPECT_EQ(historyOlder(history, "b edited"), "a");
    EXPECT_EQ(historyNewer(history, "a"), "b");
}

TEST(ChatHistoryTest, EndBrowsingThenUpStartsFromTheNewestWithTheNewDraft) {
    ChatHistory history = sentLines({"a", "b", "c"});
    (void)historyOlder(history, "old");
    (void)historyOlder(history, "c");
    endBrowsing(history);
    EXPECT_FALSE(history.browsing.has_value());
    ASSERT_EQ(history.sent.size(), 3U);
    EXPECT_EQ(history.sent[0], "a");
    EXPECT_EQ(history.sent[2], "c");
    EXPECT_EQ(historyOlder(history, "new"), "c");
    EXPECT_EQ(historyNewer(history, "c"), "new");
}

}  // namespace
}  // namespace unbound::ui
