/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/chat.hpp"

#include <gtest/gtest.h>

#include <string>

namespace unbound {
namespace {

TEST(ChatTest, SanitizeDropsControlBytesAndCapsLength) {
    EXPECT_EQ(sanitizeChatText("hi\nthere\t!\x1b[0m"), "hithere![0m");
    EXPECT_EQ(sanitizeChatText(std::string(k_max_chat_text_bytes + 50, 'x')).size(),
              k_max_chat_text_bytes);
    // A line made only of control bytes sanitizes to nothing at all.
    EXPECT_TRUE(sanitizeChatText(std::string("\n\r\t\x7f")).empty());
}

}  // namespace
}  // namespace unbound
