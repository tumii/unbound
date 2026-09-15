#include "src/unbound/world/chat_command.hpp"

#include <gtest/gtest.h>

#include <string>
#include <vector>

namespace unbound {
namespace {

TEST(ChatCommandTest, IsChatCommandDetectsALeadingSlashAfterLeadingWhitespace) {
    EXPECT_TRUE(isChatCommand("/map"));
    EXPECT_TRUE(isChatCommand("  /map"));
    EXPECT_TRUE(isChatCommand("/"));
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

TEST(ChatCommandTest, ParseChatCommandSlashAloneYieldsAnEmptyNameAndNoArgs) {
    ChatCommand const c = parseChatCommand("/");
    EXPECT_TRUE(c.name.empty());
    EXPECT_TRUE(c.args.empty());
}

TEST(ChatCommandTest, ParseChatCommandTrailingWhitespaceOnlyYieldsNoArgs) {
    ChatCommand const c = parseChatCommand("/map   ");
    EXPECT_EQ(c.name, "map");
    EXPECT_TRUE(c.args.empty());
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
