#include "src/unbound/server/chat_commands.hpp"

#include <gtest/gtest.h>

#include <span>
#include <string>
#include <variant>
#include <vector>

#include "src/unbound/server/game_server.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/chat.hpp"
#include "src/unbound/world/chat_command.hpp"

// server/chat_commands.hpp's own contract: runChatCommand's four reply shapes (list, unique
// match, several matches, no/unknown match) and handleChatOrCommand's routing between a command
// and GameServer::postChat.
namespace unbound {
namespace {

std::vector<std::string> const k_cave_only{"cave"};

CommandContext mapContext(std::span<std::string const> names) {
    CommandContext context;
    context.map_names = names;
    return context;
}

ChatCommand mapCommand(std::vector<std::string> args = {}) {
    ChatCommand c;
    c.name = "map";
    c.args = std::move(args);
    return c;
}

TEST(RunChatCommandTest, BareMapListsEveryNameOnceAndNeverSplitsAName) {
    // 15 distinct names, none a prefix/substring of another, so a later
    // "appears twice" find can only mean an actual duplicate or a split name.
    std::vector<std::string> const names = {"alpha",   "bravo", "charlie", "delta",    "echo",
                                            "foxtrot", "golf",  "hotel",   "india",    "juliett",
                                            "kilo",    "lima",  "mike",    "november", "oscar"};

    CommandReply const reply = runChatCommand(mapCommand(), mapContext(names));
    EXPECT_FALSE(reply.command.has_value());
    ASSERT_FALSE(reply.lines.empty());
    for (std::string const& line : reply.lines) {
        EXPECT_LE(line.size(), k_max_chat_text_bytes);
    }
    // Every name appears exactly once across the whole reply, never split
    // across two lines.
    std::string joined;
    for (std::string const& line : reply.lines) joined += line + " ";
    for (std::string const& name : names) {
        std::size_t const first = joined.find(name);
        ASSERT_NE(first, std::string::npos) << name << " missing from the reply";
        EXPECT_EQ(joined.find(name, first + 1), std::string::npos) << name << " appears twice";
    }
}

TEST(RunChatCommandTest, UniqueNeedleMatchSetsMapToLoad) {
    std::vector<std::string> const names = {"arx_novena_ta", "cave", "testbed"};
    CommandReply const reply = runChatCommand(mapCommand({"cave"}), mapContext(names));
    ASSERT_TRUE(reply.command.has_value());
    EXPECT_EQ(std::get<ChangeMapCommand>(*reply.command).stem, "cave");
}

TEST(RunChatCommandTest, SeveralMatchesListsThemAndSetsNoMapToLoad) {
    std::vector<std::string> const names = {"dangerous_crossing_t1", "dangerous_crossing_t2",
                                            "dangerous_crossing_ta", "arx_novena_ta"};
    CommandReply const reply = runChatCommand(mapCommand({"crossing"}), mapContext(names));
    EXPECT_FALSE(reply.command.has_value());
    std::string joined;
    for (std::string const& line : reply.lines) joined += line + " ";
    EXPECT_NE(joined.find("dangerous_crossing_t1"), std::string::npos);
    EXPECT_NE(joined.find("dangerous_crossing_t2"), std::string::npos);
    EXPECT_NE(joined.find("dangerous_crossing_ta"), std::string::npos);
    EXPECT_EQ(joined.find("arx_novena_ta"), std::string::npos);
}

TEST(RunChatCommandTest, NoMatchNamesTheNeedleInTheReply) {
    std::vector<std::string> const names = {"cave", "testbed"};
    CommandReply const reply = runChatCommand(mapCommand({"zzz"}), mapContext(names));
    EXPECT_FALSE(reply.command.has_value());
    ASSERT_EQ(reply.lines.size(), 1u);
    EXPECT_EQ(reply.lines[0], "no map matches 'zzz'");
}

TEST(RunChatCommandTest, ExtraArgsAfterTheFirstAreIgnored) {
    std::vector<std::string> const names = {"cave", "testbed"};
    CommandReply const reply =
        runChatCommand(mapCommand({"cave", "extra", "args"}), mapContext(names));
    ASSERT_TRUE(reply.command.has_value());
    EXPECT_EQ(std::get<ChangeMapCommand>(*reply.command).stem, "cave");
}

TEST(RunChatCommandTest, UnknownCommandNamesItInTheReply) {
    std::vector<std::string> const names = {"cave"};
    ChatCommand unknown;
    unknown.name = "foo";
    CommandReply const reply = runChatCommand(unknown, mapContext(names));
    EXPECT_FALSE(reply.command.has_value());
    ASSERT_EQ(reply.lines.size(), 1u);
    EXPECT_EQ(reply.lines[0], "unknown command /foo");
}

TEST(RunChatCommandTest, EmptyCommandNameIsUnknownWithAnEmptyName) {
    std::vector<std::string> const names = {"cave"};
    ChatCommand const command_parsed_from_slash_alone;
    CommandReply const reply = runChatCommand(command_parsed_from_slash_alone, mapContext(names));
    ASSERT_EQ(reply.lines.size(), 1u);
    EXPECT_EQ(reply.lines[0], "unknown command /");
}

// --- handleChatOrCommand -----------------------------------------------------------------

TEST(HandleChatOrCommandTest, ACommandNeverTouchesRecentChat) {
    GameServer server(makeFlatMap(), Slice{}, 16);
    std::uint64_t const id = server.addAgent(makeAgent(0.0, 1000.0));

    auto const result =
        handleChatOrCommand(server, id, ChatScope::k_all, "/map", mapContext(k_cave_only));
    ASSERT_TRUE(std::holds_alternative<CommandReply>(result));
    EXPECT_TRUE(server.recentChat().empty());
}

TEST(HandleChatOrCommandTest, AnOrdinaryLineRoutesThroughPostChat) {
    GameServer server(makeFlatMap(), Slice{}, 16);
    std::uint64_t const id = server.addAgent(makeAgent(0.0, 1000.0));

    auto const result =
        handleChatOrCommand(server, id, ChatScope::k_all, "hello there", mapContext({}));
    ASSERT_TRUE(std::holds_alternative<ChatLine>(result));
    ChatLine const& line = std::get<ChatLine>(result);
    EXPECT_EQ(line.from_agent, id);
    EXPECT_EQ(line.text, "hello there");
    ASSERT_EQ(server.recentChat().size(), 1u);
    EXPECT_EQ(server.recentChat().front().text, "hello there");
}

TEST(HandleChatOrCommandTest, WhitespaceOnlyTextIsRefused) {
    GameServer server(makeFlatMap(), Slice{}, 16);
    std::uint64_t const id = server.addAgent(makeAgent(0.0, 1000.0));

    auto const result = handleChatOrCommand(server, id, ChatScope::k_all, "   ", mapContext({}));
    EXPECT_TRUE(std::holds_alternative<std::monostate>(result));
    EXPECT_TRUE(server.recentChat().empty());
}

}  // namespace
}  // namespace unbound
