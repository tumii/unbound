/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/chat_line_rated.hpp"

#include <gtest/gtest.h>

#include <string>
#include <string_view>

#include "src/unbound/world/chat.hpp"
#include "src/unbound/world/chat_command.hpp"

namespace unbound {
namespace {

using namespace std::string_view_literals;

TEST(ChatLineRatedTest, ACommandLineIsNotRated) {
    for (std::string_view text : {"/y"sv, "\\help"sv, "!force map drop"sv, "  /n"sv}) {
        EXPECT_FALSE(chatLineRated(text)) << text;
    }
}

TEST(ChatLineRatedTest, ALineThatIsACommandOnlyAfterSanitizingIsNotRated) {
    EXPECT_FALSE(chatLineRated("/\x01y"sv));
    EXPECT_FALSE(
        chatLineRated("!\x7f"
                      "force restart"sv));
}

TEST(ChatLineRatedTest, OrdinaryChatIsRated) {
    for (std::string_view text : {"hi"sv, "hi /map"sv, "/ hi"sv, "/1"sv, "!!!"sv, "/"sv}) {
        EXPECT_TRUE(chatLineRated(text)) << text;
    }
}

TEST(ChatLineRatedTest, AnEmptyOrWhitespaceOnlyLineIsRated) {
    EXPECT_TRUE(chatLineRated(""sv));
    EXPECT_TRUE(chatLineRated("   "sv));
}

// The client's predicate is the server's verdict on the sanitized text.
TEST(ChatLineRatedTest, AgreesWithTheServersCommandVerdictOnTheSanitizedText) {
    for (std::string_view text :
         {"/y"sv, "\\help"sv, "!force map drop"sv, "  /n"sv, "/\x01y"sv, "\x02/n"sv, "hi"sv,
          "hi /map"sv, "/ hi"sv, "/1"sv, "!!!"sv, "/"sv, ""sv, "   "sv, "\x01"sv}) {
        EXPECT_EQ(chatLineRated(text), !isChatCommand(sanitizeChatText(std::string(text)))) << text;
    }
}

}  // namespace
}  // namespace unbound
