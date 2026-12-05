/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/chat_command.hpp"

#include <gtest/gtest.h>

#include <string>
#include <vector>

namespace unbound {
namespace {

TEST(ChatCommandTest, IsChatCommandDetectsALeadingSlashAfterLeadingWhitespace) {
    EXPECT_TRUE(isChatCommand("/map"));
    EXPECT_TRUE(isChatCommand("  /map"));
    EXPECT_TRUE(isChatCommand("\\map"));
    EXPECT_TRUE(isChatCommand("!map"));
    EXPECT_FALSE(isChatCommand("/"));
    EXPECT_FALSE(isChatCommand("!!!"));
    EXPECT_FALSE(isChatCommand("map"));
    EXPECT_FALSE(isChatCommand(""));
    EXPECT_FALSE(isChatCommand(" a/b"));
}

TEST(ChatCommandTest, ParseChatCommandLowerCasesTheNameAndKeepsArgsInOriginalCase) {
    ChatCommand const c = parseChatCommand("/Map ARX x");
    EXPECT_EQ(c.name, "map");
    ASSERT_EQ(c.args.size(), 2u);
    EXPECT_EQ(c.args[0], "ARX");
    EXPECT_EQ(c.args[1], "x");
}

TEST(ChatCommandTest, ParseChatCommandTrailingWhitespaceOnlyYieldsNoArgs) {
    ChatCommand const c = parseChatCommand("/map   ");
    EXPECT_EQ(c.name, "map");
    EXPECT_TRUE(c.args.empty());
}

TEST(ChatCommandTest, IsChatCommandAcceptsEachPrefixFollowedByALetter) {
    for (char const* text :
         {"/a", "\\a", "!a", "/Z", "\\Q", "!M", " /map", "\t\\map", " \t !map", "/force restart"}) {
        EXPECT_TRUE(isChatCommand(text)) << text;
    }
}

TEST(ChatCommandTest, IsChatCommandRefusesAPrefixNotFollowedByALetter) {
    for (char const* text : {"/", "\\", "!", "  /", "/ x", "! hi", "\\\tx", "/1", "!9", "/.", "!?",
                             "/_map", "!!!", "\\/", "//map", "!/map"}) {
        EXPECT_FALSE(isChatCommand(text)) << text;
    }
}

TEST(ChatCommandTest, IsChatCommandRefusesOrdinaryChat) {
    for (char const* text : {"", " ", " \t ", "hi /map", "hi !map", "a", "map"}) {
        EXPECT_FALSE(isChatCommand(text)) << text;
    }
}

TEST(ChatCommandTest, ParseChatCommandTheThreePrefixesParseEqual) {
    for (char const* text : {"/Map a B", "\\map a B", "!MAP a B", "  !mAp a B"}) {
        ChatCommand const c = parseChatCommand(text);
        EXPECT_EQ(c.name, "map") << text;
        EXPECT_EQ(c.args, (std::vector<std::string>{"a", "B"})) << text;
    }
}

TEST(ChatCommandTest, ParseChatCommandRunsOfWhitespaceGiveNoEmptyArgs) {
    ChatCommand const c = parseChatCommand("!force   Big \t Bob   kick \t ");
    EXPECT_EQ(c.name, "force");
    EXPECT_EQ(c.args, (std::vector<std::string>{"Big", "Bob", "kick"}));
}

TEST(ChatCommandTest, ParseChatCommandANameKeepsUnderscoresAndDigits) {
    EXPECT_EQ(parseChatCommand("/dev_test_map").name, "dev_test_map");
    EXPECT_EQ(parseChatCommand("\\A1 x").name, "a1");
    EXPECT_TRUE(parseChatCommand("/a").args.empty());
}

TEST(ChatCommandTest, MatchMapNamesEmptyNeedleReturnsEveryNameInInputOrder) {
    std::vector<std::string> const names = {"alpha", "beta", "gamma"};
    EXPECT_EQ(matchMapNames(names, ""), names);
}

// An exact (case-insensitive) match wins even though it is itself a substring
// of another entry -- "arx" must not be swallowed by "arx_novena_ta".
TEST(ChatCommandTest, MatchMapNamesExactCaseInsensitiveMatchWinsOverABroaderSubstring) {
    std::vector<std::string> const names = {"arx_novena_ta", "arx"};
    std::vector<std::string> const matches = matchMapNames(names, "ARX");
    ASSERT_EQ(matches.size(), 1u);
    EXPECT_EQ(matches[0], "arx");
}

TEST(ChatCommandTest, MatchMapNamesSubstringMatchesComeBackInInputOrder) {
    std::vector<std::string> const names = {"dangerous_crossing_ta", "dangerous_crossing_t1",
                                            "arx_novena_ta"};
    std::vector<std::string> const matches = matchMapNames(names, "crossing");
    ASSERT_EQ(matches.size(), 2u);
    EXPECT_EQ(matches[0], "dangerous_crossing_ta");
    EXPECT_EQ(matches[1], "dangerous_crossing_t1");
}

TEST(ChatCommandTest, MatchMapNamesNoMatchReturnsEmpty) {
    std::vector<std::string> const names = {"alpha", "beta"};
    EXPECT_TRUE(matchMapNames(names, "zzz").empty());
}

}  // namespace
}  // namespace unbound
