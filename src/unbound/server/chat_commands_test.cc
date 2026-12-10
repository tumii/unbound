/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/server/chat_commands.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <functional>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <variant>
#include <vector>

#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/server/bot_roster.hpp"
#include "src/unbound/server/flag_presence.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/server/server_command.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/chat.hpp"
#include "src/unbound/world/chat_command.hpp"
#include "src/unbound/world/map_flag_modes.hpp"
#include "src/unbound/world/team_palette.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/game/bot_limit.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/game/offered_modes.hpp"

// server/chat_commands.hpp's own contract: runChatCommand's four reply shapes (list, unique
// match, several matches, no/unknown match) and handleChatOrCommand's routing between a command
// and GameServer::postChat.
namespace unbound {
namespace {

std::vector<std::string> const k_cave_only{"cave"};

CommandContext mapContext(std::span<std::string const> names) {
    CommandContext context;
    context.map_names = names;
    context.rights = CommandRights::k_host;
    return context;
}

ChatCommand listCommand(std::string what, std::vector<std::string> args = {}) {
    ChatCommand c;
    c.name = "list";
    c.args.push_back(std::move(what));
    for (std::string& arg : args) c.args.push_back(std::move(arg));
    return c;
}

ChatCommand forceCommand(std::string sub, std::vector<std::string> args = {}) {
    ChatCommand c;
    c.name = "force";
    c.args.push_back(std::move(sub));
    for (std::string& arg : args) c.args.push_back(std::move(arg));
    return c;
}

ChatCommand forcePlayerCommand(std::string action, std::vector<std::string> needle = {}) {
    ChatCommand c;
    c.name = "force";
    c.args.push_back(std::move(action));
    for (std::string& word : needle) c.args.push_back(std::move(word));
    return c;
}

TEST(RunChatCommandTest, ListMapsNamesEveryMapOnceAndNeverSplitsAName) {
    // 15 distinct names, none a prefix/substring of another, so a later
    // "appears twice" find can only mean an actual duplicate or a split name.
    std::vector<std::string> const names = {"alpha",   "bravo", "charlie", "delta",    "echo",
                                            "foxtrot", "golf",  "hotel",   "india",    "juliett",
                                            "kilo",    "lima",  "mike",    "november", "oscar"};

    CommandReply const reply = runChatCommand(listCommand("maps"), mapContext(names));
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
    CommandReply const reply = runChatCommand(forceCommand("map", {"cave"}), mapContext(names));
    ASSERT_TRUE(reply.command.has_value());
    EXPECT_EQ(std::get<ChangeMapCommand>(*reply.command).stem, "cave");
}

TEST(RunChatCommandTest, SeveralMatchesListsThemAndSetsNoMapToLoad) {
    std::vector<std::string> const names = {"dangerous_crossing_t1", "dangerous_crossing_t2",
                                            "dangerous_crossing_ta", "arx_novena_ta"};
    CommandReply const reply = runChatCommand(forceCommand("map", {"crossing"}), mapContext(names));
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
    CommandReply const reply = runChatCommand(forceCommand("map", {"zzz"}), mapContext(names));
    EXPECT_FALSE(reply.command.has_value());
    ASSERT_EQ(reply.lines.size(), 1u);
    EXPECT_EQ(reply.lines[0], "no map matches 'zzz'");
}

TEST(RunChatCommandTest, MoreThanAMapAndAModeGiveUsage) {
    std::vector<std::string> const names = {"cave", "testbed"};
    CommandReply const reply =
        runChatCommand(forceCommand("map", {"cave", "extra", "args"}), mapContext(names));
    EXPECT_FALSE(reply.command.has_value());
    EXPECT_EQ(reply.lines, (std::vector<std::string>{"usage: /map <map> [<mode>]"}));
}

TEST(RunChatCommandTest, UnknownCommandNamesItInTheReply) {
    std::vector<std::string> const names = {"cave"};
    ChatCommand unknown;
    unknown.name = "foo";
    CommandReply const reply = runChatCommand(unknown, mapContext(names));
    EXPECT_FALSE(reply.command.has_value());
    ASSERT_EQ(reply.lines.size(), 1u);
    EXPECT_EQ(reply.lines[0], "unknown command /foo; see /help");
}

TEST(RunChatCommandTest, EmptyCommandNameIsUnknownWithAnEmptyName) {
    std::vector<std::string> const names = {"cave"};
    ChatCommand const command_parsed_from_slash_alone;
    CommandReply const reply = runChatCommand(command_parsed_from_slash_alone, mapContext(names));
    ASSERT_EQ(reply.lines.size(), 1u);
    EXPECT_EQ(reply.lines[0], "unknown command /; see /help");
}

TEST(RunChatCommandTest, UniqueMapMatchRepliesChangingMap) {
    std::vector<std::string> const names = {"cave", "testbed"};
    CommandReply const reply = runChatCommand(forceCommand("map", {"test"}), mapContext(names));
    ASSERT_TRUE(reply.command.has_value());
    EXPECT_EQ(std::get<ChangeMapCommand>(*reply.command).stem, "testbed");
    ASSERT_EQ(reply.lines.size(), 1u);
    EXPECT_EQ(reply.lines[0],
              "changing map to testbed (" + std::string(modeName(ModeRules{}.kind)) + ")");
}

// --- Shared helpers -------------------------------------------------

ChatCommand cmd(std::string name, std::vector<std::string> args = {}) {
    ChatCommand c;
    c.name = std::move(name);
    c.args = std::move(args);
    return c;
}

CommandContext modeContext(ModeKind kind, std::span<CommandPlayer const> players = {},
                           std::size_t bot_count = 0, bool hosts_slice_wars = false) {
    CommandContext context;
    context.rules = rulesFor(kind);
    context.players = players;
    context.bot_count = bot_count;
    context.map_hosts_slice_wars = hosts_slice_wars;
    context.rights = CommandRights::k_host;
    return context;
}

// The two documented reply shapes: a refusal (lines, no command) or an accepted command (lines
// and a command). Either way every line fits one chat message.
void expectWellFormed(CommandReply const& reply) {
    EXPECT_FALSE(reply.lines.empty());
    for (std::string const& line : reply.lines) EXPECT_LE(line.size(), k_max_chat_text_bytes);
}

std::string joinLines(std::vector<std::string> const& lines) {
    std::string joined;
    for (std::string const& line : lines) joined += line + " ";
    return joined;
}

void expectRefusal(CommandReply const& reply, std::string const& line) {
    expectWellFormed(reply);
    EXPECT_FALSE(reply.command.has_value());
    ASSERT_EQ(reply.lines.size(), 1u);
    EXPECT_EQ(reply.lines[0], line);
}

CommandPlayer human(std::uint64_t id, std::string name, std::uint8_t team = 1) {
    return CommandPlayer{.agent_id = id, .name = std::move(name), .team = team};
}

CommandPlayer bot(std::uint64_t id, std::string name, std::uint8_t team = 1) {
    return CommandPlayer{.agent_id = id, .name = std::move(name), .team = team, .is_bot = true};
}

CommandPlayer host(std::uint64_t id, std::string name, std::uint8_t team = 1) {
    return CommandPlayer{.agent_id = id, .name = std::move(name), .team = team, .is_host = true};
}

// --- resolvePlayer ------------------------------------------------------------------------

TEST(ResolvePlayerTest, AnExactCaseInsensitiveNameWinsOverASubstring) {
    std::vector<CommandPlayer> const players = {human(1, "Annabel"), human(2, "Ann")};
    PlayerResolution const r = resolvePlayer(players, "ann");
    ASSERT_TRUE(r.agent_id.has_value());
    EXPECT_EQ(*r.agent_id, 2u);
    EXPECT_TRUE(r.lines.empty());
}

TEST(ResolvePlayerTest, AUniqueSubstringChoosesCaseInsensitively) {
    std::vector<CommandPlayer> const players = {human(1, "Alice"), human(2, "Bob")};
    PlayerResolution const r = resolvePlayer(players, "LIC");
    ASSERT_TRUE(r.agent_id.has_value());
    EXPECT_EQ(*r.agent_id, 1u);
}

TEST(ResolvePlayerTest, SeveralHumansListTheirNamesInPlayersOrder) {
    std::vector<CommandPlayer> const players = {human(1, "carol"), human(2, "zed"),
                                                human(3, "caroline")};
    PlayerResolution const r = resolvePlayer(players, "car");
    EXPECT_FALSE(r.agent_id.has_value());
    ASSERT_EQ(r.lines.size(), 1u);
    EXPECT_EQ(r.lines[0], "matches: carol, caroline");
}

TEST(ResolvePlayerTest, AmbiguousLongNamesWrapIntoBoundedLinesWithEveryName) {
    std::vector<CommandPlayer> players;
    std::vector<std::string> names;
    for (int i = 0; i < 12; ++i) {
        names.push_back("player_with_a_rather_long_name_number_" + std::to_string(i) + "x");
        players.push_back(human(static_cast<std::uint64_t>(i + 1), names.back()));
    }
    PlayerResolution const r = resolvePlayer(players, "rather");
    EXPECT_FALSE(r.agent_id.has_value());
    ASSERT_GT(r.lines.size(), 1u);
    EXPECT_EQ(r.lines[0].rfind("matches: ", 0), 0u);
    for (std::string const& line : r.lines) EXPECT_LE(line.size(), k_max_chat_text_bytes);
    std::string const joined = joinLines(r.lines);
    for (std::string const& name : names) EXPECT_NE(joined.find(name), std::string::npos) << name;
}

TEST(ResolvePlayerTest, IdenticalBotNamesChooseTheHighestId) {
    std::vector<CommandPlayer> const players = {bot(7, "bot_heavy"), bot(12, "bot_heavy"),
                                                bot(9, "bot_heavy"), bot(3, "bot_light")};
    PlayerResolution const r = resolvePlayer(players, "bot_heavy");
    ASSERT_TRUE(r.agent_id.has_value());
    EXPECT_EQ(*r.agent_id, 12u);
}

TEST(ResolvePlayerTest, IdenticalBotNamesBySubstringAlsoChooseTheHighestId) {
    std::vector<CommandPlayer> const players = {bot(7, "bot_heavy"), bot(12, "bot_heavy"),
                                                human(1, "alice")};
    PlayerResolution const r = resolvePlayer(players, "heav");
    ASSERT_TRUE(r.agent_id.has_value());
    EXPECT_EQ(*r.agent_id, 12u);
}

TEST(ResolvePlayerTest, BotsWithDifferentNamesContainingTheNeedleAreAmbiguous) {
    std::vector<CommandPlayer> const players = {bot(7, "bot_heavy"), bot(8, "bot_light")};
    PlayerResolution const r = resolvePlayer(players, "bot");
    EXPECT_FALSE(r.agent_id.has_value());
    ASSERT_FALSE(r.lines.empty());
    EXPECT_EQ(r.lines[0].rfind("matches: ", 0), 0u);
}

TEST(ResolvePlayerTest, AHumanAndABotWithTheSameNameAreAmbiguous) {
    std::vector<CommandPlayer> const players = {human(1, "bot_heavy"), bot(9, "bot_heavy")};
    PlayerResolution const r = resolvePlayer(players, "bot_heavy");
    EXPECT_FALSE(r.agent_id.has_value());
    ASSERT_FALSE(r.lines.empty());
    EXPECT_EQ(r.lines[0].rfind("matches: ", 0), 0u);
}

TEST(ResolvePlayerTest, NoMatchRepliesWithTheNeedle) {
    std::vector<CommandPlayer> const players = {human(1, "alice")};
    PlayerResolution const r = resolvePlayer(players, "zzz");
    EXPECT_FALSE(r.agent_id.has_value());
    ASSERT_EQ(r.lines.size(), 1u);
    EXPECT_EQ(r.lines[0], "no player matches 'zzz'");
}

TEST(ResolvePlayerTest, AnEmptyNeedleMatchesNobody) {
    std::vector<CommandPlayer> const players = {human(1, "alice"), human(2, "bob")};
    PlayerResolution const r = resolvePlayer(players, "");
    EXPECT_FALSE(r.agent_id.has_value());
    ASSERT_EQ(r.lines.size(), 1u);
    EXPECT_EQ(r.lines[0], "no player matches ''");
}

TEST(ResolvePlayerTest, AnEmptyPlayerListMatchesNobody) {
    PlayerResolution const r = resolvePlayer({}, "alice");
    EXPECT_FALSE(r.agent_id.has_value());
    ASSERT_EQ(r.lines.size(), 1u);
    EXPECT_EQ(r.lines[0], "no player matches 'alice'");
}

TEST(ResolvePlayerTest, AHugeUnmatchedNeedleIsClamped) {
    PlayerResolution const r = resolvePlayer({}, std::string(4 * k_max_chat_text_bytes, 'q'));
    ASSERT_EQ(r.lines.size(), 1u);
    EXPECT_LE(r.lines[0].size(), k_max_chat_text_bytes);
}

// --- /mode --------------------------------------------------------------------------------

TEST(ModeCommandTest, ListModesNamesTheCurrentModeAndTheOfferedModes) {
    CommandReply const reply = runChatCommand(listCommand("modes"), modeContext(ModeKind::k_tdm));
    expectWellFormed(reply);
    EXPECT_FALSE(reply.command.has_value());
    EXPECT_EQ(reply.lines[0].rfind("mode: tdm; modes: ", 0), 0u);
    std::string const joined = joinLines(reply.lines);
    for (ModeKind const kind : k_all_mode_kinds) {
        EXPECT_EQ(joined.find(std::string(modeName(kind))) != std::string::npos,
                  isOfferedMode(kind))
            << modeName(kind);
    }
}

TEST(ModeCommandTest, AUniqueNeedleSetsThatMode) {
    CommandReply const reply =
        runChatCommand(forceCommand("mode", {"tdm"}), modeContext(ModeKind::k_roam));
    expectWellFormed(reply);
    ASSERT_TRUE(reply.command.has_value());
    EXPECT_EQ(std::get<SetModeCommand>(*reply.command).kind, ModeKind::k_tdm);
    ASSERT_EQ(reply.lines.size(), 1u);
    EXPECT_EQ(reply.lines[0], "changing mode to tdm");
}

// --- Parse-time flag-mode refusal ----------------------------------------------------------

// The running map offers one flag only; "twoflag" in the catalogue offers both layouts.
std::vector<std::string> const k_flag_maps{"oneflag", "twoflag"};
std::map<std::string, MapFlagModes, std::less<>> const k_flag_catalogue{
    {"oneflag", MapFlagModes{.one_flag = true}},
    {"twoflag", MapFlagModes{.one_flag = true, .two_flag = true}}};

CommandContext flagContext(ModeKind kind) {
    CommandContext context = modeContext(kind);
    context.map_names = k_flag_maps;
    context.configured_rules = rulesFor(kind);
    context.active_map_flag_modes = MapFlagModes{.one_flag = true};
    context.active_map_stem = "oneflag";
    context.map_flag_modes = &k_flag_catalogue;
    return context;
}

TEST(FlagModeAtParseTest, AModeTheActiveMapHasNoFlagsForIsRefusedWithoutACommand) {
    CommandContext const context = flagContext(ModeKind::k_tdm);
    CommandReply const reply = runChatCommand(forceCommand("mode", {"ctf"}), context);
    expectWellFormed(reply);
    EXPECT_FALSE(reply.command.has_value());
    std::optional<std::string> const want = flagModeRefusal(
        rulesFor(ModeKind::k_ctf), "ctf", MapFlagModes{.one_flag = true}, "oneflag");
    ASSERT_TRUE(want.has_value());
    EXPECT_EQ(reply.lines, std::vector<std::string>{*want});
}

TEST(FlagModeAtParseTest, AVoteOnARefusedModeIsNeverCalled) {
    CommandContext context = flagContext(ModeKind::k_tdm);
    context.rights = CommandRights::k_player;
    CommandReply const reply = runChatCommand(cmd("vote", {"mode", "ctf"}), context);
    EXPECT_FALSE(reply.command.has_value()) << "no vote is called";
    EXPECT_FALSE(reply.lines.empty());
}

TEST(FlagModeAtParseTest, AMapThatOffersTheModesFlagsIsAccepted) {
    CommandContext const context = flagContext(ModeKind::k_tdm);
    CommandReply const reply = runChatCommand(forceCommand("map", {"twoflag", "ctf"}), context);
    ASSERT_TRUE(reply.command.has_value());
    EXPECT_TRUE(std::holds_alternative<ChangeMapCommand>(*reply.command));
}

TEST(FlagModeAtParseTest, AMapChangeToAMapWithoutTheModesFlagsIsRefused) {
    CommandContext const context = flagContext(ModeKind::k_tdm);
    CommandReply const reply = runChatCommand(forceCommand("mode", {"ctf", "oneflag"}), context);
    EXPECT_FALSE(reply.command.has_value());
    ASSERT_EQ(reply.lines.size(), 1u);
    EXPECT_NE(reply.lines[0].find("oneflag"), std::string::npos);
}

TEST(FlagModeAtParseTest, AMapChangeWithoutAModeIsCheckedAgainstTheRunningMode) {
    CommandContext context = flagContext(ModeKind::k_ctf);
    CommandReply const refused = runChatCommand(forceCommand("map", {"oneflag"}), context);
    EXPECT_FALSE(refused.command.has_value()) << "the running ctf needs flags oneflag lacks";
    ASSERT_EQ(refused.lines.size(), 1u);
    EXPECT_NE(refused.lines[0].find("oneflag"), std::string::npos);
    context.rights = CommandRights::k_player;
    EXPECT_FALSE(runChatCommand(cmd("vote", {"map", "oneflag"}), context).command.has_value())
        << "no vote is called";
    context.rights = CommandRights::k_host;
    EXPECT_TRUE(runChatCommand(forceCommand("map", {"twoflag"}), context).command.has_value());
}

TEST(FlagModeAtParseTest, AFlaglessModeAndUnknownFlagsAreNotChecked) {
    CommandContext context = flagContext(ModeKind::k_ctf);
    EXPECT_TRUE(runChatCommand(forceCommand("mode", {"tdm"}), context).command.has_value());
    context.active_map_flag_modes.reset();
    EXPECT_TRUE(runChatCommand(forceCommand("mode", {"ctf"}), context).command.has_value())
        << "unknown active flags leave the check to the executor";
    context.map_flag_modes = nullptr;
    EXPECT_TRUE(
        runChatCommand(forceCommand("map", {"oneflag", "ctf"}), context).command.has_value())
        << "an unknown catalogue leaves the check to the executor";
}

TEST(ModeCommandTest, SeveralMatchesListThemWithoutACommand) {
    CommandReply const reply =
        runChatCommand(forceCommand("mode", {"a"}), modeContext(ModeKind::k_roam));
    expectWellFormed(reply);
    EXPECT_FALSE(reply.command.has_value());
    EXPECT_EQ(reply.lines[0].rfind("matches: ", 0), 0u);
    std::string const joined = joinLines(reply.lines);
    for (char const* name : {"roam", "ffa"}) {
        EXPECT_NE(joined.find(name), std::string::npos) << name;
    }
}

TEST(ModeCommandTest, NoMatchNamesTheNeedle) {
    expectRefusal(runChatCommand(forceCommand("mode", {"zzz"}), modeContext(ModeKind::k_roam)),
                  "no mode matches 'zzz'");
}

TEST(ModeCommandTest, HiddenModesMatchNothing) {
    for (char const* needle : {"control", "roughball", "slice_wars", "contr"}) {
        for (bool const hosts : {false, true}) {
            CommandReply const reply = runChatCommand(forceCommand("mode", {needle}),
                                                      modeContext(ModeKind::k_roam, {}, 0, hosts));
            EXPECT_FALSE(reply.command.has_value()) << needle;
            expectRefusal(reply, std::string("no mode matches '") + needle + "'");
        }
    }
}

TEST(ModeCommandTest, AnOfferedExactNameIsAcceptedCaseInsensitively) {
    CommandReply const reply =
        runChatCommand(forceCommand("mode", {"FFA"}), modeContext(ModeKind::k_roam));
    ASSERT_TRUE(reply.command.has_value());
    EXPECT_EQ(std::get<SetModeCommand>(*reply.command).kind, ModeKind::k_ffa);
}

TEST(ModeCommandTest, ASubstringOfSeveralOfferedModesListsThemWithoutACommand) {
    struct Case {
        char const* needle;
        std::vector<char const*> names;
    };
    for (Case const& c : {Case{"d", {"duel", "tdm"}}, Case{"o", {"roam", "shootout"}}}) {
        CommandReply const reply =
            runChatCommand(forceCommand("mode", {c.needle}), modeContext(ModeKind::k_roam));
        expectWellFormed(reply);
        EXPECT_FALSE(reply.command.has_value()) << c.needle;
        ASSERT_FALSE(reply.lines.empty());
        EXPECT_EQ(reply.lines[0].rfind("matches: ", 0), 0u) << c.needle;
        std::string const joined = joinLines(reply.lines);
        for (char const* name : c.names) {
            EXPECT_NE(joined.find(name), std::string::npos) << c.needle << ": " << name;
        }
    }
}

TEST(ModeCommandTest, HiddenModesNeverAppearAmongSeveralMatches) {
    CommandReply const reply =
        runChatCommand(forceCommand("mode", {"a"}), modeContext(ModeKind::k_roam));
    std::string const joined = joinLines(reply.lines);
    for (ModeKind const kind : k_all_mode_kinds) {
        if (isOfferedMode(kind)) continue;
        EXPECT_EQ(joined.find(std::string(modeName(kind))), std::string::npos) << modeName(kind);
    }
}

TEST(ModeCommandTest, ASubstringSharedOnlyWithAHiddenModeIsNowUnique) {
    CommandReply const reply =
        runChatCommand(forceCommand("mode", {"ro"}), modeContext(ModeKind::k_tdm));
    ASSERT_TRUE(reply.command.has_value());
    EXPECT_EQ(std::get<SetModeCommand>(*reply.command).kind, ModeKind::k_roam);
    EXPECT_EQ(reply.lines, std::vector<std::string>{"changing mode to roam"});
}

TEST(ModeCommandTest, HiddenNamesInAnyCaseAndHiddenOnlySubstringsMatchNothing) {
    for (char const* needle : {"Control", "rough"}) {
        expectRefusal(runChatCommand(forceCommand("mode", {needle}),
                                     modeContext(ModeKind::k_roam, {}, 0, true)),
                      std::string("no mode matches '") + needle + "'");
    }
}

TEST(ModeCommandTest, ARunningHiddenModeIsNamedFirstButNotOffered) {
    CommandReply const reply =
        runChatCommand(listCommand("modes"), modeContext(ModeKind::k_slice_wars, {}, 0, true));
    EXPECT_FALSE(reply.command.has_value());
    ASSERT_FALSE(reply.lines.empty());
    std::string const prefix =
        "mode: " + std::string(modeName(ModeKind::k_slice_wars)) + "; modes: ";
    ASSERT_EQ(reply.lines[0].rfind(prefix, 0), 0u) << reply.lines[0];
    std::string const joined = joinLines(reply.lines).substr(prefix.size());
    EXPECT_EQ(joined.find(std::string(modeName(ModeKind::k_slice_wars))), std::string::npos)
        << joined;
}

// --- /force restart -----------------------------------------------------------------------------

TEST(RestartCommandTest, RestartsAndIgnoresArgs) {
    for (std::vector<std::string> args :
         {std::vector<std::string>{}, std::vector<std::string>{"now", "please"}}) {
        CommandReply const reply =
            runChatCommand(forceCommand("restart", std::move(args)), modeContext(ModeKind::k_tdm));
        ASSERT_TRUE(reply.command.has_value());
        EXPECT_TRUE(std::holds_alternative<RestartCommand>(*reply.command));
        ASSERT_EQ(reply.lines.size(), 1u);
        EXPECT_EQ(reply.lines[0], "restarting the match");
    }
}

// --- /force bot ---------------------------------------------------------------------------------

std::string const k_bot_usage = "usage: /bot spawn <team> <count> [l|m|h]";

TEST(BotCommandTest, SpawnWithASuitToken) {
    CommandReply const reply =
        runChatCommand(forceCommand("bot", {"spawn", "2", "3", "h"}), modeContext(ModeKind::k_tdm));
    expectWellFormed(reply);
    ASSERT_TRUE(reply.command.has_value());
    SpawnBotsCommand const& spawn = std::get<SpawnBotsCommand>(*reply.command);
    EXPECT_EQ(spawn.team, 2);
    EXPECT_EQ(spawn.count, 3);
    ASSERT_TRUE(spawn.suit.has_value());
    EXPECT_EQ(*spawn.suit, suit::SuitType::k_heavy);
    ASSERT_EQ(reply.lines.size(), 1u);
    EXPECT_EQ(reply.lines[0], "spawning 3 bots on team 2");
}

TEST(BotCommandTest, WithoutASuitTokenTheSuitIsUnset) {
    CommandReply const reply =
        runChatCommand(forceCommand("bot", {"spawn", "1", "3"}), modeContext(ModeKind::k_tdm));
    ASSERT_TRUE(reply.command.has_value());
    EXPECT_FALSE(std::get<SpawnBotsCommand>(*reply.command).suit.has_value());
}

TEST(BotCommandTest, SpawnAndSuitTokensAreCaseInsensitive) {
    struct Case {
        char const* token;
        suit::SuitType suit;
    };
    for (Case const c : {Case{"l", suit::SuitType::k_light}, Case{"M", suit::SuitType::k_medium},
                         Case{"H", suit::SuitType::k_heavy}}) {
        CommandReply const reply = runChatCommand(forceCommand("bot", {"SPAWN", "1", "2", c.token}),
                                                  modeContext(ModeKind::k_tdm));
        ASSERT_TRUE(reply.command.has_value()) << c.token;
        EXPECT_EQ(std::get<SpawnBotsCommand>(*reply.command).suit, c.suit) << c.token;
    }
}

TEST(BotCommandTest, MalformedArgumentsGiveUsage) {
    std::vector<std::vector<std::string>> const bad = {
        {},
        {"spawn"},
        {"spawn", "1"},
        {"summon", "1", "2"},
        {"spawn", "x", "2"},
        {"spawn", "1", "x"},
        {"spawn", "1", "2", "x"},
        {"spawn", "1", "2", "h", "extra"},
        {"spawn", "+1", "2"},
        {"spawn", "1", "1.0"},
        {"spawn", "-1", "2"},
        {"spawn", "0x1", "2"},
        {"spawn", "1", "1234567890"},  // ten digits
    };
    for (std::vector<std::string> const& args : bad) {
        SCOPED_TRACE(joinLines(args));
        expectRefusal(runChatCommand(forceCommand("bot", args), modeContext(ModeKind::k_tdm)),
                      k_bot_usage);
    }
}

TEST(BotCommandTest, TeamMustBePlayableInTheMode) {
    EXPECT_TRUE(
        runChatCommand(forceCommand("bot", {"spawn", "0", "1"}), modeContext(ModeKind::k_roam))
            .command);
    expectRefusal(
        runChatCommand(forceCommand("bot", {"spawn", "0", "1"}), modeContext(ModeKind::k_tdm)),
        "no team 0 in tdm");
    expectRefusal(
        runChatCommand(forceCommand("bot", {"spawn", "3", "1"}), modeContext(ModeKind::k_tdm)),
        "no team 3 in tdm");
    expectRefusal(
        runChatCommand(forceCommand("bot", {"spawn", "1", "1"}), modeContext(ModeKind::k_roam)),
        "no team 1 in roam");
}

TEST(BotCommandTest, CountBoundaries) {
    auto const run = [](int count) {
        return runChatCommand(forceCommand("bot", {"spawn", "1", std::to_string(count)}),
                              modeContext(ModeKind::k_tdm));
    };
    std::string const refusal = "count must be 1.." + std::to_string(k_max_bot_spawn_per_command);
    expectRefusal(run(0), refusal);
    expectRefusal(run(k_max_bot_spawn_per_command + 1), refusal);
    CommandReply const one = run(1);
    ASSERT_TRUE(one.command.has_value());
    EXPECT_EQ(std::get<SpawnBotsCommand>(*one.command).count, 1);
    CommandReply const most = run(k_max_bot_spawn_per_command);
    ASSERT_TRUE(most.command.has_value());
    EXPECT_EQ(std::get<SpawnBotsCommand>(*most.command).count, k_max_bot_spawn_per_command);
}

TEST(BotCommandTest, TheRosterCapIsChecked) {
    std::size_t const present = k_max_bots - 2;
    CommandReply const fits = runChatCommand(forceCommand("bot", {"spawn", "1", "2"}),
                                             modeContext(ModeKind::k_tdm, {}, present));
    EXPECT_TRUE(fits.command.has_value());
    expectRefusal(runChatCommand(forceCommand("bot", {"spawn", "1", "3"}),
                                 modeContext(ModeKind::k_tdm, {}, present)),
                  "bot limit is " + std::to_string(k_max_bots) + " (" + std::to_string(present) +
                      " present or queued)");
}

TEST(BotCommandTest, OnePastTheCapIsRefusedAsPresentOrQueued) {
    std::size_t const present = k_max_bots - 1;
    expectRefusal(runChatCommand(forceCommand("bot", {"spawn", "1", "2"}),
                                 modeContext(ModeKind::k_tdm, {}, present)),
                  "bot limit is " + std::to_string(k_max_bots) + " (" + std::to_string(present) +
                      " present or queued)");
}

TEST(BotCommandTest, ASpawnFillingTheCapExactlyIsAccepted) {
    CommandReply const reply = runChatCommand(forceCommand("bot", {"spawn", "1", "2"}),
                                              modeContext(ModeKind::k_tdm, {}, k_max_bots - 2));
    ASSERT_TRUE(reply.command.has_value());
    EXPECT_EQ(std::get<SpawnBotsCommand>(*reply.command).count, 2);
}

TEST(BotCommandTest, ATeamAboveAByteIsRefusedNotWrapped) {
    expectRefusal(
        runChatCommand(forceCommand("bot", {"spawn", "257", "1"}), modeContext(ModeKind::k_tdm)),
        "no team 257 in tdm");
}

TEST(BotCommandTest, TeamIsCheckedBeforeCount) {
    expectRefusal(
        runChatCommand(forceCommand("bot", {"spawn", "3", "99"}), modeContext(ModeKind::k_tdm)),
        "no team 3 in tdm");
}

// --- /force kick <player>
// --------------------------------------------------------------------------------

TEST(KickCommandTest, NoPlayerGivesUsage) {
    expectRefusal(runChatCommand(cmd("force", {"kick"}), modeContext(ModeKind::k_tdm)),
                  "usage: /kick <player>");
}

TEST(KickCommandTest, KicksAResolvedPlayer) {
    std::vector<CommandPlayer> const players = {host(0, "hoster"), human(5, "alice"),
                                                bot(9, "bot_light")};
    CommandReply const reply =
        runChatCommand(forcePlayerCommand("kick", {"ALI"}), modeContext(ModeKind::k_tdm, players));
    expectWellFormed(reply);
    ASSERT_TRUE(reply.command.has_value());
    EXPECT_EQ(std::get<KickCommand>(*reply.command).agent_id, 5u);
    ASSERT_EQ(reply.lines.size(), 1u);
    EXPECT_EQ(reply.lines[0], "kicking alice");

    CommandReply const bot_reply = runChatCommand(forcePlayerCommand("kick", {"bot_light"}),
                                                  modeContext(ModeKind::k_tdm, players));
    ASSERT_TRUE(bot_reply.command.has_value());
    EXPECT_EQ(std::get<KickCommand>(*bot_reply.command).agent_id, 9u);
}

TEST(KickCommandTest, AMultiWordNeedleIsJoinedWithSingleSpaces) {
    std::vector<CommandPlayer> const players = {human(5, "big bob"), human(6, "bob")};
    CommandReply const reply = runChatCommand(forcePlayerCommand("kick", {"big", "bob"}),
                                              modeContext(ModeKind::k_tdm, players));
    ASSERT_TRUE(reply.command.has_value());
    EXPECT_EQ(std::get<KickCommand>(*reply.command).agent_id, 5u);
    EXPECT_EQ(reply.lines[0], "kicking big bob");
}

// --- /force spec <player>
// --------------------------------------------------------------------------------

// --- /forfeit -----------------------------------------------------------------------------

TEST(ForfeitCommandTest, YieldsAForfeitForTheSenderWithNoLinesWhateverTheArgs) {
    for (std::vector<std::string> const& args :
         {std::vector<std::string>{}, std::vector<std::string>{"x"}}) {
        CommandContext context = modeContext(ModeKind::k_duel);
        context.sender = 42;
        CommandReply const reply = runChatCommand(cmd("forfeit", args), context);
        EXPECT_TRUE(reply.lines.empty());
        ASSERT_TRUE(reply.command.has_value());
        ASSERT_TRUE(std::holds_alternative<ForfeitCommand>(*reply.command));
        EXPECT_EQ(std::get<ForfeitCommand>(*reply.command).agent_id, 42u);
    }
}

// --- /ready and /force ready --------------------------------------------------------------

CommandContext phaseContext(MatchPhase phase, std::span<CommandPlayer const> players = {}) {
    CommandContext context = modeContext(ModeKind::k_tdm, players);
    context.phase = phase;
    context.sender = 42;
    return context;
}

TEST(ReadyCommandTest, InWarmupYieldsAReadyForTheSenderWithNoLinesWhateverTheArgs) {
    for (std::vector<std::string> const& args :
         {std::vector<std::string>{}, std::vector<std::string>{"x", "y"}}) {
        CommandReply const reply =
            runChatCommand(cmd("ready", args), phaseContext(MatchPhase::k_warmup));
        EXPECT_TRUE(reply.lines.empty());
        ASSERT_TRUE(reply.command.has_value());
        ASSERT_TRUE(std::holds_alternative<ReadyCommand>(*reply.command));
        EXPECT_EQ(std::get<ReadyCommand>(*reply.command).agent_id, 42u);
    }
}

TEST(ReadyCommandTest, OutsideWarmupIsRefusedWhateverTheArgs) {
    for (MatchPhase const phase : {MatchPhase::k_live, MatchPhase::k_intermission}) {
        for (std::vector<std::string> const& args :
             {std::vector<std::string>{}, std::vector<std::string>{"x"}}) {
            expectRefusal(runChatCommand(cmd("ready", args), phaseContext(phase)),
                          "ready is only in warmup");
        }
    }
}

TEST(ForceReadyCommandTest, InWarmupYieldsAForceReadyForTheSenderWithNoLinesWhateverTheArgs) {
    for (std::vector<std::string> const& args :
         {std::vector<std::string>{}, std::vector<std::string>{"x", "y"}}) {
        CommandReply const reply =
            runChatCommand(forceCommand("ready", args), phaseContext(MatchPhase::k_warmup));
        EXPECT_TRUE(reply.lines.empty());
        ASSERT_TRUE(reply.command.has_value());
        ASSERT_TRUE(std::holds_alternative<ForceReadyCommand>(*reply.command));
        EXPECT_EQ(std::get<ForceReadyCommand>(*reply.command).agent_id, 42u);
    }
}

TEST(ForceReadyCommandTest, OutsideWarmupIsRefused) {
    for (MatchPhase const phase : {MatchPhase::k_live, MatchPhase::k_intermission}) {
        expectRefusal(runChatCommand(forceCommand("ready"), phaseContext(phase)),
                      "ready is only in warmup");
    }
}

TEST(ForceReadyCommandTest, TheSubCommandWordIsCaseInsensitive) {
    CommandReply const reply =
        runChatCommand(forceCommand("ReAdY"), phaseContext(MatchPhase::k_warmup));
    ASSERT_TRUE(reply.command.has_value());
    EXPECT_TRUE(std::holds_alternative<ForceReadyCommand>(*reply.command));
}

TEST(ForceReadyCommandTest, ReadyIsReservedAndNeverTakenAsAPlayerName) {
    std::vector<CommandPlayer> const players = {human(5, "ready", 1), human(6, "readyman", 2)};
    for (char const* action : {"kick", "spec", "core"}) {
        CommandReply const warm = runChatCommand(forceCommand("ready", {action}),
                                                 phaseContext(MatchPhase::k_warmup, players));
        ASSERT_TRUE(warm.command.has_value()) << action;
        EXPECT_TRUE(std::holds_alternative<ForceReadyCommand>(*warm.command)) << action;

        expectRefusal(runChatCommand(forceCommand("ready", {action}),
                                     phaseContext(MatchPhase::k_live, players)),
                      "ready is only in warmup");
    }
}

TEST(SpecCommandTest, APlayerNameAfterForceIsAnUnknownCommand) {
    expectRefusal(runChatCommand(cmd("force", {"alice", "x"}), modeContext(ModeKind::k_tdm)),
                  "unknown command /force alice; see /list commands");
}

TEST(SpecCommandTest, MovesAHumanToSpectators) {
    std::vector<CommandPlayer> const players = {host(0, "hoster"), human(5, "alice")};
    for (std::string const needle : {"alice", "hoster"}) {
        CommandReply const reply = runChatCommand(forcePlayerCommand("spec", {needle}),
                                                  modeContext(ModeKind::k_tdm, players));
        expectWellFormed(reply);
        ASSERT_TRUE(reply.command.has_value()) << needle;
        EXPECT_EQ(std::get<SpectateCommand>(*reply.command).agent_id, needle == "alice" ? 5u : 0u);
        EXPECT_EQ(reply.lines[0], "moving " + needle + " to spectators");
    }
}

TEST(SpecCommandTest, ASpectatorIsAlreadySpectating) {
    std::vector<CommandPlayer> const players = {human(5, "alice", k_spectator_team)};
    expectRefusal(runChatCommand(forcePlayerCommand("spec", {"alice"}),
                                 modeContext(ModeKind::k_tdm, players)),
                  "alice is already spectating");
}

TEST(SpecCommandTest, AnUnresolvedNeedleRepliesWithResolvePlayersLines) {
    expectRefusal(runChatCommand(forcePlayerCommand("spec", {"zzz"}), modeContext(ModeKind::k_tdm)),
                  "no player matches 'zzz'");
}

// --- /force core|deep|merc <player> ------------------------------------------------------

TEST(TeamCommandTest, APlayerNameFirstIsAnUnknownCommand) {
    std::vector<CommandPlayer> const players = {human(5, "alice")};
    for (std::vector<std::string> const& args :
         std::vector<std::vector<std::string>>{{"alice"}, {"alice", "team"}, {"alice", "1"}}) {
        SCOPED_TRACE(joinLines(args));
        expectRefusal(runChatCommand(cmd("force", args), modeContext(ModeKind::k_tdm, players)),
                      "unknown command /force alice; see /list commands");
    }
}

TEST(TeamCommandTest, MovesAPlayerToAnotherTeam) {
    std::vector<CommandPlayer> const players = {human(5, "alice", 2), bot(9, "bot_heavy", 2)};
    CommandReply const reply = runChatCommand(forcePlayerCommand("core", {"alice"}),
                                              modeContext(ModeKind::k_tdm, players));
    expectWellFormed(reply);
    ASSERT_TRUE(reply.command.has_value());
    MoveTeamCommand const& move = std::get<MoveTeamCommand>(*reply.command);
    EXPECT_EQ(move.agent_id, 5u);
    EXPECT_EQ(move.team, 1);
    ASSERT_EQ(reply.lines.size(), 1u);
    EXPECT_EQ(reply.lines[0], "moving alice to CORE");

    CommandReply const bot_reply = runChatCommand(forcePlayerCommand("CORE", {"bot_heavy"}),
                                                  modeContext(ModeKind::k_tdm, players));
    ASSERT_TRUE(bot_reply.command.has_value());
    EXPECT_EQ(std::get<MoveTeamCommand>(*bot_reply.command).agent_id, 9u);
}

TEST(TeamCommandTest, ASpectatorMayBeMovedOntoATeam) {
    std::vector<CommandPlayer> const players = {human(5, "alice", k_spectator_team)};
    CommandReply const reply = runChatCommand(forcePlayerCommand("deep", {"alice"}),
                                              modeContext(ModeKind::k_tdm, players));
    ASSERT_TRUE(reply.command.has_value());
    EXPECT_EQ(std::get<MoveTeamCommand>(*reply.command).team, 2);
}

TEST(TeamCommandTest, TheTeamWordMustBePlayableInTheMode) {
    std::vector<CommandPlayer> const players = {human(5, "alice", 1)};
    expectRefusal(runChatCommand(forcePlayerCommand("merc", {"alice"}),
                                 modeContext(ModeKind::k_tdm, players)),
                  "MERC is not a team in tdm");
    expectRefusal(runChatCommand(forcePlayerCommand("core", {"alice"}),
                                 modeContext(ModeKind::k_roam, players)),
                  "CORE is not a team in roam");
    CommandReply const merc = runChatCommand(forcePlayerCommand("merc", {"alice"}),
                                             modeContext(ModeKind::k_roam, players));
    ASSERT_TRUE(merc.command.has_value());
    EXPECT_EQ(std::get<MoveTeamCommand>(*merc.command).team, 0);
}

TEST(TeamCommandTest, TheTeamIsCheckedBeforeTheNeedleIsResolved) {
    expectRefusal(runChatCommand(forcePlayerCommand("merc", {"zzz"}), modeContext(ModeKind::k_tdm)),
                  "MERC is not a team in tdm");
}

TEST(TeamCommandTest, TheCurrentTeamIsRefused) {
    std::vector<CommandPlayer> const players = {human(5, "alice", 2)};
    expectRefusal(runChatCommand(forcePlayerCommand("deep", {"alice"}),
                                 modeContext(ModeKind::k_tdm, players)),
                  "alice is already on DEEP");
}

TEST(TeamCommandTest, AnUnresolvedPlayerRepliesWithResolvePlayersLines) {
    expectRefusal(runChatCommand(forcePlayerCommand("core", {"zzz"}), modeContext(ModeKind::k_tdm)),
                  "no player matches 'zzz'");
}

TEST(TeamCommandTest, TheNeedleIsEveryArgAfterTheWord) {
    std::vector<CommandPlayer> const players = {human(5, "big bob", 2), human(6, "bob", 2)};
    CommandReply const reply = runChatCommand(forcePlayerCommand("core", {"big", "bob"}),
                                              modeContext(ModeKind::k_tdm, players));
    ASSERT_TRUE(reply.command.has_value());
    EXPECT_EQ(std::get<MoveTeamCommand>(*reply.command).agent_id, 5u);
}

TEST(ForceCommandTest, NoArgsGiveTheUsageAndTheForcibleCommands) {
    CommandReply const reply = runChatCommand(cmd("force"), modeContext(ModeKind::k_tdm));
    expectWellFormed(reply);
    EXPECT_FALSE(reply.command.has_value());
    ASSERT_GE(reply.lines.size(), 2u);
    EXPECT_EQ(reply.lines[0], "usage: /force <command> [<args>]");
    EXPECT_EQ(reply.lines[1].rfind("commands: ", 0), 0u);
}

TEST(ForceCommandTest, SubCommandWordsAreCaseInsensitive) {
    std::vector<std::string> const names = {"cave", "testbed"};
    CommandContext context = modeContext(ModeKind::k_roam);
    context.map_names = names;
    CommandReply const map = runChatCommand(cmd("force", {"MAP", "cave"}), context);
    ASSERT_TRUE(map.command.has_value());
    EXPECT_EQ(std::get<ChangeMapCommand>(*map.command).stem, "cave");
    CommandReply const restart = runChatCommand(cmd("force", {"ReStArT"}), context);
    ASSERT_TRUE(restart.command.has_value());
    EXPECT_TRUE(std::holds_alternative<RestartCommand>(*restart.command));
    CommandReply const bot = runChatCommand(cmd("force", {"Bot", "spawn", "0", "1"}), context);
    ASSERT_TRUE(bot.command.has_value());
    EXPECT_TRUE(std::holds_alternative<SpawnBotsCommand>(*bot.command));
}

TEST(ForceCommandTest, ActionWordsAreCaseInsensitive) {
    std::vector<CommandPlayer> const players = {human(5, "alice", 1)};
    CommandContext const context = modeContext(ModeKind::k_tdm, players);
    CommandReply const kick = runChatCommand(forcePlayerCommand("KiCk", {"alice"}), context);
    ASSERT_TRUE(kick.command.has_value());
    EXPECT_EQ(std::get<KickCommand>(*kick.command).agent_id, 5u);
    CommandReply const spec = runChatCommand(forcePlayerCommand("SPEC", {"alice"}), context);
    ASSERT_TRUE(spec.command.has_value());
    EXPECT_EQ(std::get<SpectateCommand>(*spec.command).agent_id, 5u);
    CommandReply const deep = runChatCommand(forcePlayerCommand("Deep", {"alice"}), context);
    ASSERT_TRUE(deep.command.has_value());
    EXPECT_EQ(std::get<MoveTeamCommand>(*deep.command).team, 2);
}

TEST(ForceCommandTest, TeamWordsNameMercCoreAndDeep) {
    std::vector<CommandPlayer> const players = {human(5, "alice", k_spectator_team)};
    CommandReply const merc = runChatCommand(forcePlayerCommand("merc", {"alice"}),
                                             modeContext(ModeKind::k_roam, players));
    ASSERT_TRUE(merc.command.has_value());
    EXPECT_EQ(std::get<MoveTeamCommand>(*merc.command).team, 0);
    EXPECT_EQ(merc.lines, (std::vector<std::string>{"moving alice to MERC"}));
    for (auto const& [word, team, name] :
         {std::tuple{"core", 1, "CORE"}, std::tuple{"deep", 2, "DEEP"}}) {
        CommandReply const reply = runChatCommand(forcePlayerCommand(word, {"alice"}),
                                                  modeContext(ModeKind::k_tdm, players));
        ASSERT_TRUE(reply.command.has_value()) << word;
        EXPECT_EQ(std::get<MoveTeamCommand>(*reply.command).agent_id, 5u);
        EXPECT_EQ(std::get<MoveTeamCommand>(*reply.command).team, team);
        EXPECT_EQ(reply.lines, (std::vector<std::string>{std::string("moving alice to ") + name}));
    }
}

TEST(ForceCommandTest, UnderATeamlessModeOnlyMercIsPlayable) {
    std::vector<CommandPlayer> const players = {human(5, "alice", 0)};
    expectRefusal(runChatCommand(forcePlayerCommand("deep", {"alice"}),
                                 modeContext(ModeKind::k_roam, players)),
                  "DEEP is not a team in roam");
    expectRefusal(
        runChatCommand(forcePlayerCommand("core", {"zzz"}), modeContext(ModeKind::k_roam)),
        "CORE is not a team in roam");
    expectRefusal(runChatCommand(forcePlayerCommand("merc", {"alice"}),
                                 modeContext(ModeKind::k_roam, players)),
                  "alice is already on MERC");
}

TEST(ForceCommandTest, OneArgIsNotAPlayerForm) {
    for (char const* only : {"kick", "spec", "core", "deep", "merc"}) {
        expectRefusal(runChatCommand(cmd("force", {only}), modeContext(ModeKind::k_tdm)),
                      std::string("usage: /") + only + " <player>");
    }
    expectRefusal(runChatCommand(cmd("force", {"alice"}), modeContext(ModeKind::k_tdm)),
                  "unknown command /force alice; see /list commands");
}

TEST(ForceCommandTest, ReservedFirstWordsWinOverAPlayerOfThatName) {
    std::vector<CommandPlayer> const players = {human(5, "restart", 1), human(6, "map", 1)};
    CommandContext const context = modeContext(ModeKind::k_tdm, players);
    CommandReply const restart = runChatCommand(cmd("force", {"restart", "kick"}), context);
    ASSERT_TRUE(restart.command.has_value());
    EXPECT_TRUE(std::holds_alternative<RestartCommand>(*restart.command));
    CommandReply const map = runChatCommand(cmd("force", {"map", "kick"}), context);
    EXPECT_FALSE(map.command.has_value());
    EXPECT_EQ(map.lines, (std::vector<std::string>{"no map matches 'kick'"}));
}

TEST(ForceCommandTest, ReservedFirstWordsSelectTheSubCommand) {
    std::vector<std::string> const names = {"cave", "kick_arena"};
    CommandReply const reply = runChatCommand(forceCommand("map", {"kick"}), mapContext(names));
    ASSERT_TRUE(reply.command.has_value());
    EXPECT_EQ(std::get<ChangeMapCommand>(*reply.command).stem, "kick_arena");
}

TEST(ForceCommandTest, MapAndModeWithoutANeedleGiveUsage) {
    expectRefusal(runChatCommand(cmd("force", {"map"}), modeContext(ModeKind::k_tdm)),
                  "usage: /map <map> [<mode>]");
    expectRefusal(runChatCommand(cmd("force", {"MODE"}), modeContext(ModeKind::k_tdm)),
                  "usage: /mode <mode> [<map>]");
}

TEST(ListingCommandTest, ListMapsAndModesNeverYieldACommand) {
    std::vector<std::string> const names = {"cave", "cavern", "testbed"};
    CommandContext context = modeContext(ModeKind::k_roam);
    context.map_names = names;
    for (std::vector<std::string> const& args : std::vector<std::vector<std::string>>{
             {}, {"cave"}, {"cav"}, {"zzz"}, {"tdm"}, {"slice_wars"}, {"restart"}, {"a", "b"}}) {
        SCOPED_TRACE(joinLines(args));
        CommandReply const map = runChatCommand(listCommand("maps", args), context);
        expectWellFormed(map);
        EXPECT_FALSE(map.command.has_value());
        CommandReply const mode = runChatCommand(listCommand("modes", args), context);
        expectWellFormed(mode);
        EXPECT_FALSE(mode.command.has_value());
    }
}

TEST(ListingCommandTest, ListMapsWithAFilterListsTheMatches) {
    std::vector<std::string> const names = {"cave", "cavern", "testbed"};
    EXPECT_EQ(runChatCommand(listCommand("maps", {"test"}), mapContext(names)).lines,
              (std::vector<std::string>{"maps: testbed"}));
    EXPECT_EQ(runChatCommand(listCommand("maps", {"CAVE"}), mapContext(names)).lines,
              (std::vector<std::string>{"maps: cave"}));
    std::vector<std::string> const several =
        runChatCommand(listCommand("maps", {"cav"}), mapContext(names)).lines;
    ASSERT_FALSE(several.empty());
    EXPECT_EQ(several[0].rfind("maps: ", 0), 0u);
    std::string const joined = joinLines(several);
    EXPECT_NE(joined.find("cavern"), std::string::npos);
    EXPECT_EQ(joined.find("testbed"), std::string::npos);
    EXPECT_EQ(runChatCommand(listCommand("maps", {"zzz"}), mapContext(names)).lines,
              (std::vector<std::string>{"no maps entry matches 'zzz'"}));
}

TEST(HelpCommandTest, RepliesWithTheConstantAndNoCommand) {
    for (CommandRights const rights :
         {CommandRights::k_player, CommandRights::k_admin, CommandRights::k_host}) {
        for (std::vector<std::string> const& args :
             std::vector<std::vector<std::string>>{{}, {"x"}, {"force", "map"}}) {
            CommandContext context = modeContext(ModeKind::k_tdm);
            context.rights = rights;
            CommandReply const reply = runChatCommand(cmd("help", args), context);
            EXPECT_FALSE(reply.command.has_value());
            ASSERT_EQ(reply.lines.size(), k_chat_command_help.size());
            for (std::size_t i = 0; i < reply.lines.size(); ++i) {
                EXPECT_EQ(reply.lines[i], k_chat_command_help[i]);
            }
        }
    }
}

TEST(HelpCommandTest, ListsReadyAndForceReady) {
    auto const listed = [](std::string_view prefix) {
        return std::any_of(k_chat_command_help.begin(), k_chat_command_help.end(),
                           [&](std::string_view line) { return line.starts_with(prefix); });
    };
    EXPECT_TRUE(listed("/ready "));
    EXPECT_TRUE(listed("/force ready "));
}

TEST(HelpCommandTest, EveryLineIsNonEmptyAndAtMostFortyEightBytes) {
    for (std::string_view const line : k_chat_command_help) {
        EXPECT_FALSE(line.empty());
        EXPECT_LE(line.size(), 48u) << line;
    }
}

TEST(RemovedCommandsTest, OldTopLevelNamesAreUnknown) {
    for (char const* name : {"team", "vote_map"}) {
        CommandReply const with_args =
            runChatCommand(cmd(name, {"1", "alice"}), modeContext(ModeKind::k_tdm));
        EXPECT_FALSE(with_args.command.has_value()) << name;
        expectRefusal(runChatCommand(cmd(name), modeContext(ModeKind::k_tdm)),
                      std::string("unknown command /") + name + "; see /help");
    }
}

// --- /vote, /y /yes /n /no ----------------------------------------------------------------

TEST(HelpCommandTest, ListsTheVoteForms) {
    auto const listed = [](std::string_view prefix) {
        return std::any_of(k_chat_command_help.begin(), k_chat_command_help.end(),
                           [&](std::string_view line) { return line.starts_with(prefix); });
    };
    EXPECT_TRUE(listed("others: /vote <command>"));
    EXPECT_TRUE(listed("/y /yes or /n /no"));
}

std::vector<std::string> const k_vote_maps{"cave", "drop", "dune"};

CommandContext voteContext(ModeKind kind, std::span<CommandPlayer const> players = {},
                           bool hosts_slice_wars = false) {
    CommandContext context = modeContext(kind, players, 0, hosts_slice_wars);
    context.map_names = k_vote_maps;
    context.sender = 42;
    return context;
}

// The accepted shape: no lines, a CallVoteCommand from the sender.
CallVoteCommand expectCall(CommandReply const& reply) {
    EXPECT_TRUE(reply.lines.empty());
    EXPECT_TRUE(reply.command.has_value());
    if (!reply.command || !std::holds_alternative<CallVoteCommand>(*reply.command)) {
        ADD_FAILURE() << "no CallVoteCommand";
        return {};
    }
    CallVoteCommand const call = std::get<CallVoteCommand>(*reply.command);
    EXPECT_EQ(call.caller, 42u);
    return call;
}

TEST(VoteCommandTest, NoArgsGiveTheUsageAndTheVotableCommands) {
    CommandReply const reply = runChatCommand(cmd("vote"), voteContext(ModeKind::k_tdm));
    EXPECT_FALSE(reply.command.has_value());
    ASSERT_GE(reply.lines.size(), 2u);
    EXPECT_EQ(reply.lines[0], "usage: /vote <command> [<args>]");
    EXPECT_EQ(reply.lines[1].rfind("commands: ", 0), 0u);
}

TEST(VoteCommandTest, AMapWithoutAModeKeepsTheCurrentMode) {
    CallVoteCommand const call =
        expectCall(runChatCommand(cmd("vote", {"map", "cav"}), voteContext(ModeKind::k_tdm)));
    ASSERT_TRUE(std::holds_alternative<ChangeMapCommand>(call.proposal));
    ChangeMapCommand const& change = std::get<ChangeMapCommand>(call.proposal);
    EXPECT_EQ(change.stem, "cave");
    EXPECT_FALSE(change.mode.has_value());
    EXPECT_EQ(call.question, "map cave (" + std::string(modeName(ModeKind::k_tdm)) + ")");
}

TEST(VoteCommandTest, TheCurrentModeLeavesTheModeUnset) {
    CallVoteCommand const call = expectCall(
        runChatCommand(cmd("vote", {"map", "cave", std::string(modeName(ModeKind::k_tdm))}),
                       voteContext(ModeKind::k_tdm)));
    ASSERT_TRUE(std::holds_alternative<ChangeMapCommand>(call.proposal));
    EXPECT_FALSE(std::get<ChangeMapCommand>(call.proposal).mode.has_value());
    EXPECT_EQ(call.question, "map cave (" + std::string(modeName(ModeKind::k_tdm)) + ")");
}

TEST(VoteCommandTest, AnotherModeIsCarriedAndNamed) {
    CallVoteCommand const call = expectCall(
        runChatCommand(cmd("vote", {"map", "drop", std::string(modeName(ModeKind::k_ctf))}),
                       voteContext(ModeKind::k_tdm)));
    ASSERT_TRUE(std::holds_alternative<ChangeMapCommand>(call.proposal));
    ChangeMapCommand const& change = std::get<ChangeMapCommand>(call.proposal);
    EXPECT_EQ(change.stem, "drop");
    EXPECT_EQ(change.mode, ModeKind::k_ctf);
    EXPECT_EQ(call.question, "map drop (" + std::string(modeName(ModeKind::k_ctf)) + ")");
}

TEST(VoteCommandTest, SliceWarsMatchesNoOfferedMode) {
    for (bool const hosts : {false, true}) {
        expectRefusal(runChatCommand(cmd("vote", {"map", "cave", "slice_wars"}),
                                     voteContext(ModeKind::k_tdm, {}, hosts)),
                      "no mode matches 'slice_wars'");
    }
}

TEST(VoteCommandTest, HiddenModesAndHiddenOnlySubstringsMatchNoMode) {
    for (char const* needle : {"control", "Control", "roughball", "rough", "contr", "zzz"}) {
        expectRefusal(runChatCommand(cmd("vote", {"map", "cave", needle}),
                                     voteContext(ModeKind::k_tdm, {}, true)),
                      std::string("no mode matches '") + needle + "'");
    }
}

TEST(VoteCommandTest, OfferedModesAcceptedByExactNameOrNowUniqueSubstring) {
    for (auto const& [needle, kind] :
         {std::pair{"FFA", ModeKind::k_ffa}, std::pair{"ro", ModeKind::k_roam}}) {
        CallVoteCommand const call = expectCall(
            runChatCommand(cmd("vote", {"map", "cave", needle}), voteContext(ModeKind::k_tdm)));
        ASSERT_TRUE(std::holds_alternative<ChangeMapCommand>(call.proposal));
        EXPECT_EQ(std::get<ChangeMapCommand>(call.proposal).mode, kind) << needle;
    }
}

TEST(VoteCommandTest, ASubstringOfSeveralOfferedModesListsThem) {
    CommandReply const reply =
        runChatCommand(cmd("vote", {"map", "cave", "d"}), voteContext(ModeKind::k_tdm));
    EXPECT_FALSE(reply.command.has_value());
    ASSERT_FALSE(reply.lines.empty());
    EXPECT_EQ(reply.lines[0].rfind("matches: ", 0), 0u);
    std::string const joined = joinLines(reply.lines);
    EXPECT_NE(joined.find("duel"), std::string::npos);
    EXPECT_NE(joined.find("tdm"), std::string::npos);
}

TEST(VoteCommandTest, SeveralOrNoMapMatchesAnswerAsForceMap) {
    CommandContext const context = voteContext(ModeKind::k_tdm);
    CommandReply const several = runChatCommand(cmd("vote", {"map", "d"}), context);
    CommandReply const force_several = runChatCommand(forceCommand("map", {"d"}), context);
    ASSERT_FALSE(force_several.lines.empty());
    ASSERT_TRUE(force_several.lines[0].starts_with("matches: ")) << "test setup";
    EXPECT_FALSE(several.command.has_value());
    EXPECT_EQ(several.lines, force_several.lines);

    expectRefusal(runChatCommand(cmd("vote", {"map", "zzz"}), context), "no map matches 'zzz'");
    expectRefusal(runChatCommand(cmd("vote", {"map", "zzz", "ctf"}), context),
                  "no map matches 'zzz'");
}

TEST(VoteCommandTest, SeveralOrNoModeMatchesAreRefused) {
    CommandContext const context = voteContext(ModeKind::k_tdm);
    CommandReply const force_several = runChatCommand(forceCommand("mode", {"a"}), context);
    ASSERT_FALSE(force_several.lines.empty());
    ASSERT_TRUE(force_several.lines[0].starts_with("matches: ")) << "test setup";
    CommandReply const several = runChatCommand(cmd("vote", {"map", "cave", "a"}), context);
    EXPECT_FALSE(several.command.has_value());
    EXPECT_EQ(several.lines, force_several.lines);

    expectRefusal(runChatCommand(cmd("vote", {"map", "cave", "zzz"}), context),
                  "no mode matches 'zzz'");
}

TEST(VoteCommandTest, ThreeArgsWithoutAnActionWordGiveTheMapUsage) {
    expectRefusal(
        runChatCommand(cmd("vote", {"map", "cave", "tdm", "x"}), voteContext(ModeKind::k_tdm)),
        "usage: /map <map> [<mode>]");
}

TEST(VoteCommandTest, ALoneActionWordGivesItsUsage) {
    expectRefusal(runChatCommand(cmd("vote", {"kick"}), voteContext(ModeKind::k_tdm)),
                  "usage: /kick <player>");
}

TEST(VoteCommandTest, ThePlayerFormCarriesWhatForceWouldQueue) {
    std::vector<CommandPlayer> const players = {host(0, "hoster", 2), human(5, "alice", 2)};
    CommandContext const context = voteContext(ModeKind::k_tdm, players);

    CallVoteCommand const kick = expectCall(runChatCommand(cmd("vote", {"kick", "ali"}), context));
    ASSERT_TRUE(std::holds_alternative<KickCommand>(kick.proposal));
    EXPECT_EQ(std::get<KickCommand>(kick.proposal).agent_id, 5u);
    EXPECT_EQ(kick.question, "kick alice");

    CallVoteCommand const spec =
        expectCall(runChatCommand(cmd("vote", {"SPEC", "alice"}), context));
    ASSERT_TRUE(std::holds_alternative<SpectateCommand>(spec.proposal));
    EXPECT_EQ(std::get<SpectateCommand>(spec.proposal).agent_id, 5u);
    EXPECT_EQ(spec.question, "move alice to spectators");

    CallVoteCommand const core =
        expectCall(runChatCommand(cmd("vote", {"core", "alice"}), context));
    ASSERT_TRUE(std::holds_alternative<MoveTeamCommand>(core.proposal));
    EXPECT_EQ(std::get<MoveTeamCommand>(core.proposal).agent_id, 5u);
    EXPECT_EQ(std::get<MoveTeamCommand>(core.proposal).team, 1);
    EXPECT_EQ(core.question, "move alice to " + std::string(k_team_names[1]));

    std::vector<CommandPlayer> const on_core = {human(5, "alice", 1)};
    CallVoteCommand const deep = expectCall(
        runChatCommand(cmd("vote", {"deep", "alice"}), voteContext(ModeKind::k_tdm, on_core)));
    ASSERT_TRUE(std::holds_alternative<MoveTeamCommand>(deep.proposal));
    EXPECT_EQ(std::get<MoveTeamCommand>(deep.proposal).team, 2);
    EXPECT_EQ(deep.question, "move alice to " + std::string(k_team_names[2]));

    CallVoteCommand const merc = expectCall(
        runChatCommand(cmd("vote", {"merc", "alice"}), voteContext(ModeKind::k_roam, on_core)));
    ASSERT_TRUE(std::holds_alternative<MoveTeamCommand>(merc.proposal));
    EXPECT_EQ(std::get<MoveTeamCommand>(merc.proposal).team, 0);
    EXPECT_EQ(merc.question, "move alice to " + std::string(k_team_names[0]));
}

TEST(VoteCommandTest, AMultiWordNeedleIsEveryArgAfterTheWord) {
    std::vector<CommandPlayer> const players = {human(5, "big bob"), human(6, "bob")};
    CallVoteCommand const call = expectCall(
        runChatCommand(cmd("vote", {"kick", "big", "bob"}), voteContext(ModeKind::k_tdm, players)));
    ASSERT_TRUE(std::holds_alternative<KickCommand>(call.proposal));
    EXPECT_EQ(std::get<KickCommand>(call.proposal).agent_id, 5u);
    EXPECT_EQ(call.question, "kick big bob");
}

TEST(VoteCommandTest, ThePlayerFormRefusesWithForcesLines) {
    std::vector<CommandPlayer> const players = {
        host(0, "hoster", 1), human(5, "alice", 2), human(6, "alicia", 1),
        human(7, "watcher", k_spectator_team), bot(9, "bot_light", 1)};
    struct Case {
        ModeKind mode;
        std::vector<std::string> args;
    };
    std::vector<Case> const cases = {
        {ModeKind::k_tdm, {"kick", "hoster"}},     // cannot kick the host
        {ModeKind::k_tdm, {"kick", "zzz"}},        // unresolved
        {ModeKind::k_tdm, {"kick", "ali"}},        // ambiguous
        {ModeKind::k_tdm, {"spec", "bot_light"}},  // a bot cannot spectate
        {ModeKind::k_tdm, {"spec", "watcher"}},    // already spectating
        {ModeKind::k_tdm, {"spec", "zzz"}},        // unresolved
        {ModeKind::k_tdm, {"merc", "alice"}},      // not a team in the mode
        {ModeKind::k_tdm, {"merc", "zzz"}},        // team checked before the needle
        {ModeKind::k_tdm, {"deep", "alice"}},      // already on the team
        {ModeKind::k_roam, {"core", "alice"}},     // not a team in the mode
        {ModeKind::k_tdm, {"core", "zzz"}},        // unresolved
    };
    for (Case const& c : cases) {
        SCOPED_TRACE(joinLines(c.args));
        CommandContext const context = voteContext(c.mode, players);
        CommandReply const forced = runChatCommand(cmd("force", c.args), context);
        ASSERT_FALSE(forced.command.has_value()) << "test setup: /force accepted it";
        CommandReply const voted = runChatCommand(cmd("vote", c.args), context);
        EXPECT_FALSE(voted.command.has_value());
        EXPECT_EQ(voted.lines, forced.lines);
        EXPECT_FALSE(voted.lines.empty());
    }
}

TEST(VoteCommandTest, BallotWordsYieldTheSendersBallotWithNoLines) {
    for (auto const& [word, yes] : std::vector<std::tuple<std::string, bool>>{
             {"y", true}, {"yes", true}, {"n", false}, {"no", false}}) {
        for (std::vector<std::string> const& args :
             {std::vector<std::string>{}, std::vector<std::string>{"x", "y"}}) {
            SCOPED_TRACE(word);
            CommandReply const reply =
                runChatCommand(cmd(word, args), voteContext(ModeKind::k_tdm));
            EXPECT_TRUE(reply.lines.empty());
            ASSERT_TRUE(reply.command.has_value());
            ASSERT_TRUE(std::holds_alternative<CastVoteCommand>(*reply.command));
            EXPECT_EQ(std::get<CastVoteCommand>(*reply.command).agent_id, 42u);
            EXPECT_EQ(std::get<CastVoteCommand>(*reply.command).yes, yes);
        }
    }
}

// --- every reply is well formed -----------------------------------------------------------

TEST(RunChatCommandTest, EveryReplyHasBoundedNonEmptyLines) {
    std::string const long_name(3 * k_max_chat_text_bytes, 'n');
    std::vector<CommandPlayer> const players = {host(0, long_name), human(5, long_name + "a", 2),
                                                bot(9, "bot_light", 1)};
    std::vector<std::string> const maps = {"cave", "testbed"};
    std::vector<ChatCommand> const commands = {
        cmd("map"),
        cmd("map", {"cave"}),
        cmd("help"),
        cmd("force"),
        forceCommand("map", {"cave"}),
        forceCommand("map", {"zzz"}),
        listCommand("modes"),
        cmd("mode", {"r"}),
        forceCommand("mode", {"r"}),
        forceCommand("mode", {std::string(400, 'z')}),
        forceCommand("restart"),
        forceCommand("bot", {"spawn", "1", "2"}),
        forceCommand("bot", {"spawn"}),
        forcePlayerCommand("kick", {"nnn"}),
        forcePlayerCommand("kick", {long_name + "a"}),
        forcePlayerCommand("spec", {long_name + "a"}),
        forcePlayerCommand("spec", {"zz" + long_name}),
        forcePlayerCommand("core", {long_name + "a"}),
        forcePlayerCommand("deep", {long_name + "a"}),
        forcePlayerCommand("merc", {long_name + "a"}),
        cmd(""),
        cmd(std::string(400, 'u')),
    };
    for (ChatCommand const& command : commands) {
        SCOPED_TRACE(command.name.substr(0, 20));
        CommandContext context = modeContext(ModeKind::k_tdm, players);
        context.map_names = maps;
        expectWellFormed(runChatCommand(command, context));
    }
}

// --- handleChatOrCommand -----------------------------------------------------------------

TEST(HandleChatOrCommandTest, ACommandReturnsItsReplyAndCommand) {
    GameServer server(makeFlatMap(), Slice{}, 16);
    std::uint64_t const id = server.addAgent(makeAgent(0.0, 1000.0));
    auto const result = handleChatOrCommand(server, id, ChatScope::k_all, "/force restart",
                                            modeContext(ModeKind::k_roam));
    ASSERT_TRUE(std::holds_alternative<CommandReply>(result));
    CommandReply const& reply = std::get<CommandReply>(result);
    ASSERT_TRUE(reply.command.has_value());
    EXPECT_TRUE(std::holds_alternative<RestartCommand>(*reply.command));
    EXPECT_TRUE(server.recentChat().empty());
}

TEST(HandleChatOrCommandTest, ControlBytesAreStrippedBeforeParsing) {
    GameServer server(makeFlatMap(), Slice{}, 16);
    std::uint64_t const id = server.addAgent(makeAgent(0.0, 1000.0));
    auto const result = handleChatOrCommand(server, id, ChatScope::k_all,
                                            "/force re\x01st\x02"
                                            "art",
                                            modeContext(ModeKind::k_roam));
    ASSERT_TRUE(std::holds_alternative<CommandReply>(result));
    CommandReply const& reply = std::get<CommandReply>(result);
    ASSERT_TRUE(reply.command.has_value());
    EXPECT_TRUE(std::holds_alternative<RestartCommand>(*reply.command));
}

TEST(HandleChatOrCommandTest, ACommandNeverTouchesRecentChat) {
    GameServer server(makeFlatMap(), Slice{}, 16);
    std::uint64_t const id = server.addAgent(makeAgent(0.0, 1000.0));

    auto const result =
        handleChatOrCommand(server, id, ChatScope::k_all, "/map", mapContext(k_cave_only));
    ASSERT_TRUE(std::holds_alternative<CommandReply>(result));
    EXPECT_TRUE(server.recentChat().empty());
}

TEST(HandleChatOrCommandTest, AllThreePrefixesRouteToTheCommandPath) {
    GameServer server(makeFlatMap(), Slice{}, 16);
    std::uint64_t const id = server.addAgent(makeAgent(0.0, 1000.0));
    for (char const* text : {"/force restart", "\\force restart", "!force restart"}) {
        auto const result =
            handleChatOrCommand(server, id, ChatScope::k_all, text, modeContext(ModeKind::k_roam));
        ASSERT_TRUE(std::holds_alternative<CommandReply>(result)) << text;
        EXPECT_TRUE(server.recentChat().empty());
    }
}

TEST(HandleChatOrCommandTest, PrefixesNotFollowedByALetterAreOrdinaryChat) {
    GameServer server(makeFlatMap(), Slice{}, 16);
    std::uint64_t const id = server.addAgent(makeAgent(0.0, 1000.0));
    for (char const* text : {"!!!", "/"}) {
        auto const result =
            handleChatOrCommand(server, id, ChatScope::k_all, text, modeContext(ModeKind::k_roam));
        EXPECT_TRUE(std::holds_alternative<ChatLine>(result)) << text;
    }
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

// --- "record" -----------------------------------------------------------

ChatCommand recordCommand(std::vector<std::string> args = {}) {
    ChatCommand c;
    c.name = "record";
    c.args = std::move(args);
    return c;
}

CommandContext recordContext(std::optional<replay::Fidelity> recording,
                             replay::Fidelity configured = replay::Fidelity::k_low) {
    CommandContext context;
    context.recording = recording;
    context.replay_fidelity = configured;
    return context;
}

std::string const k_record_usage = "usage: /record [start [low|high] | stop]";

RecordCommand expectRecord(CommandReply const& reply, std::string const& line) {
    EXPECT_EQ(reply.lines, std::vector<std::string>{line});
    EXPECT_TRUE(reply.command.has_value() && std::holds_alternative<RecordCommand>(*reply.command));
    if (!reply.command || !std::holds_alternative<RecordCommand>(*reply.command)) return {};
    return std::get<RecordCommand>(*reply.command);
}

TEST(RecordChatCommandTest, StatusWhileIdle) {
    expectRefusal(runChatCommand(recordCommand(), recordContext(std::nullopt)), "not recording");
}

TEST(RecordChatCommandTest, StatusWhileRecording) {
    expectRefusal(runChatCommand(recordCommand(), recordContext(replay::Fidelity::k_high)),
                  "recording (high)");
}

TEST(RecordChatCommandTest, StartWithoutAFidelityUsesTheConfiguredOne) {
    RecordCommand const command =
        expectRecord(runChatCommand(recordCommand({"start"}),
                                    recordContext(std::nullopt, replay::Fidelity::k_high)),
                     "starting a high recording");
    EXPECT_EQ(command.action, RecordCommand::Action::k_start);
    EXPECT_FALSE(command.fidelity.has_value());
}

TEST(RecordChatCommandTest, StartLow) {
    RecordCommand const command =
        expectRecord(runChatCommand(recordCommand({"start", "low"}),
                                    recordContext(std::nullopt, replay::Fidelity::k_high)),
                     "starting a low recording");
    EXPECT_EQ(command.action, RecordCommand::Action::k_start);
    EXPECT_EQ(command.fidelity, replay::Fidelity::k_low);
}

TEST(RecordChatCommandTest, StartAndFidelityAreCaseInsensitive) {
    RecordCommand const command =
        expectRecord(runChatCommand(recordCommand({"START", "HIGH"}), recordContext(std::nullopt)),
                     "starting a high recording");
    EXPECT_EQ(command.action, RecordCommand::Action::k_start);
    EXPECT_EQ(command.fidelity, replay::Fidelity::k_high);
}

TEST(RecordChatCommandTest, StartWithABadFidelityIsUsage) {
    expectRefusal(runChatCommand(recordCommand({"start", "fast"}), recordContext(std::nullopt)),
                  k_record_usage);
}

TEST(RecordChatCommandTest, StartWithAnExtraArgIsUsage) {
    expectRefusal(
        runChatCommand(recordCommand({"start", "low", "now"}), recordContext(std::nullopt)),
        k_record_usage);
}

TEST(RecordChatCommandTest, UsageIsCheckedBeforeTheRecordingState) {
    expectRefusal(
        runChatCommand(recordCommand({"start", "fast"}), recordContext(replay::Fidelity::k_low)),
        k_record_usage);
}

TEST(RecordChatCommandTest, StartWhileRecordingNamesTheRunningFidelity) {
    expectRefusal(
        runChatCommand(recordCommand({"start", "low"}), recordContext(replay::Fidelity::k_high)),
        "already recording (high)");
}

TEST(RecordChatCommandTest, StopWhileIdle) {
    expectRefusal(runChatCommand(recordCommand({"stop"}), recordContext(std::nullopt)),
                  "not recording");
}

TEST(RecordChatCommandTest, StopWhileRecording) {
    RecordCommand const command = expectRecord(
        runChatCommand(recordCommand({"Stop"}), recordContext(replay::Fidelity::k_low)),
        "stopping the recording");
    EXPECT_EQ(command.action, RecordCommand::Action::k_stop);
}

TEST(RecordChatCommandTest, StopWithExtraArgsIsUsage) {
    expectRefusal(
        runChatCommand(recordCommand({"stop", "now"}), recordContext(replay::Fidelity::k_low)),
        k_record_usage);
}

TEST(RecordChatCommandTest, AnUnknownSubCommandIsUsage) {
    expectRefusal(runChatCommand(recordCommand({"fast"}), recordContext(std::nullopt)),
                  k_record_usage);
}

// --- listed versus internal maps ------------------------------------------------------------

std::vector<std::string> const k_listed{"cave", "hills"};
std::vector<std::string> const k_all{"cave", "cave_stress", "hills", "testbed"};

CommandContext catalogContext() {
    CommandContext context;
    context.map_names = k_listed;
    context.all_map_names = k_all;
    context.rights = CommandRights::k_host;
    return context;
}

ChatCommand devTestMapCommand(std::vector<std::string> args = {}) {
    ChatCommand c;
    c.name = "dev_test_map";
    c.args = std::move(args);
    return c;
}

TEST(RunChatCommandTest, ListMapsNamesOnlyTheListedMaps) {
    CommandReply const reply = runChatCommand(listCommand("maps"), catalogContext());
    EXPECT_FALSE(reply.command.has_value());
    EXPECT_EQ(reply.lines, (std::vector<std::string>{"maps: cave, hills"}));
}

TEST(RunChatCommandTest, MapNeedleMatchingOnlyAnInternalMapMatchesNothing) {
    CommandReply const reply = runChatCommand(listCommand("maps", {"testbed"}), catalogContext());
    EXPECT_FALSE(reply.command.has_value());
    EXPECT_EQ(reply.lines, (std::vector<std::string>{"no maps entry matches 'testbed'"}));
}

TEST(RunChatCommandTest, ForceMapCannotReachAnInternalMap) {
    CommandReply const reply = runChatCommand(forceCommand("map", {"testbed"}), catalogContext());
    EXPECT_FALSE(reply.command.has_value());
    EXPECT_EQ(reply.lines, (std::vector<std::string>{"no map matches 'testbed'"}));
}

TEST(RunChatCommandTest, ForceMapIsUniqueAmongTheListedMapsDespiteAnInternalMatch) {
    // "cav" is in both "cave" (listed) and "cave_stress" (internal).
    CommandReply const reply = runChatCommand(forceCommand("map", {"cav"}), catalogContext());
    ASSERT_TRUE(reply.command.has_value());
    ASSERT_TRUE(std::holds_alternative<ChangeMapCommand>(*reply.command));
    EXPECT_EQ(std::get<ChangeMapCommand>(*reply.command).stem, "cave");
    EXPECT_EQ(reply.lines,
              (std::vector<std::string>{"changing map to cave (" +
                                        std::string(modeName(ModeRules{}.kind)) + ")"}));
}

TEST(RunChatCommandTest, BareDevTestMapListsEveryMap) {
    CommandReply const reply = runChatCommand(devTestMapCommand(), catalogContext());
    EXPECT_FALSE(reply.command.has_value());
    EXPECT_EQ(reply.lines, (std::vector<std::string>{"maps: cave, cave_stress, hills, testbed"}));
}

TEST(RunChatCommandTest, DevTestMapChangesToAUniqueInternalMap) {
    CommandReply const reply = runChatCommand(devTestMapCommand({"testbed"}), catalogContext());
    ASSERT_TRUE(reply.command.has_value());
    ASSERT_TRUE(std::holds_alternative<ChangeMapCommand>(*reply.command));
    EXPECT_EQ(std::get<ChangeMapCommand>(*reply.command).stem, "testbed");
    EXPECT_EQ(reply.lines, (std::vector<std::string>{"changing map to testbed"}));
}

TEST(RunChatCommandTest, DevTestMapListsSeveralMatchesOverEveryMap) {
    CommandReply const reply = runChatCommand(devTestMapCommand({"cav"}), catalogContext());
    EXPECT_FALSE(reply.command.has_value());
    EXPECT_EQ(reply.lines, (std::vector<std::string>{"matches: cave, cave_stress"}));
}

TEST(RunChatCommandTest, DevTestMapWithNoMatchSaysSo) {
    CommandReply const reply = runChatCommand(devTestMapCommand({"zzz"}), catalogContext());
    EXPECT_FALSE(reply.command.has_value());
    EXPECT_EQ(reply.lines, (std::vector<std::string>{"no map matches 'zzz'"}));
}

TEST(ChatCommandHelpTest, HelpNeverMentionsDevTestMap) {
    for (std::string_view line : k_chat_command_help) {
        EXPECT_EQ(line.find("dev_test_map"), std::string_view::npos) << line;
    }
}

// --- /kickban, /mute, /unmute <player> ---------------------------------------------------

std::vector<CommandPlayer> moderationPlayers(bool alice_muted) {
    CommandPlayer alice = human(5, "alice");
    alice.is_muted = alice_muted;
    return {host(0, "hoster"), alice, bot(9, "bot_light")};
}

TEST(ModerationCommandTest, NoPlayerGivesEachUsage) {
    for (char const* word : {"kickban", "mute", "unmute"}) {
        expectRefusal(runChatCommand(cmd(word), modeContext(ModeKind::k_tdm)),
                      std::string("usage: /") + word + " <player>");
        expectRefusal(runChatCommand(cmd("force", {word}), modeContext(ModeKind::k_tdm)),
                      std::string("usage: /") + word + " <player>");
    }
}

TEST(ModerationCommandTest, AnUnresolvedNeedleIsRefusedLikeKick) {
    std::vector<CommandPlayer> const players = moderationPlayers(true);
    for (char const* word : {"kickban", "mute", "unmute"}) {
        expectRefusal(runChatCommand(forcePlayerCommand(word, {"zzz"}),
                                     modeContext(ModeKind::k_tdm, players)),
                      "no player matches 'zzz'");
    }
}

TEST(ModerationCommandTest, KickbanYieldsTheCommandAndNamesTheDuration) {
    std::vector<CommandPlayer> const players = moderationPlayers(false);
    CommandReply const reply = runChatCommand(forcePlayerCommand("kickban", {"ALI"}),
                                              modeContext(ModeKind::k_tdm, players));
    expectWellFormed(reply);
    ASSERT_TRUE(reply.command.has_value());
    ASSERT_TRUE(std::holds_alternative<KickBanCommand>(*reply.command));
    EXPECT_EQ(std::get<KickBanCommand>(*reply.command).agent_id, 5u);
    EXPECT_EQ(reply.lines,
              (std::vector<std::string>{"kickbanning alice for " +
                                        std::to_string(k_kickban_duration_s / 60) + " min"}));
}

TEST(ModerationCommandTest, KickbanRefusesTheHostAndBots) {
    std::vector<CommandPlayer> const players = moderationPlayers(false);
    CommandContext const context = modeContext(ModeKind::k_tdm, players);
    expectRefusal(runChatCommand(forcePlayerCommand("kickban", {"hoster"}), context),
                  "cannot kick the host");
    expectRefusal(runChatCommand(forcePlayerCommand("kickban", {"bot_light"}), context),
                  "bots cannot be banned; use kick");
}

TEST(ModerationCommandTest, MuteYieldsAMutingCommand) {
    std::vector<CommandPlayer> const players = moderationPlayers(false);
    CommandReply const reply = runChatCommand(forcePlayerCommand("mute", {"alice"}),
                                              modeContext(ModeKind::k_tdm, players));
    ASSERT_TRUE(reply.command.has_value());
    ASSERT_TRUE(std::holds_alternative<MuteCommand>(*reply.command));
    EXPECT_EQ(std::get<MuteCommand>(*reply.command).agent_id, 5u);
    EXPECT_TRUE(std::get<MuteCommand>(*reply.command).muted);
    EXPECT_EQ(reply.lines, (std::vector<std::string>{"muting alice"}));
}

TEST(ModerationCommandTest, MuteRefusesTheHostBotsAndTheAlreadyMuted) {
    std::vector<CommandPlayer> const players = moderationPlayers(true);
    CommandContext const context = modeContext(ModeKind::k_tdm, players);
    expectRefusal(runChatCommand(forcePlayerCommand("mute", {"hoster"}), context),
                  "cannot mute the host");
    expectRefusal(runChatCommand(forcePlayerCommand("mute", {"bot_light"}), context),
                  "bots cannot be muted");
    expectRefusal(runChatCommand(forcePlayerCommand("mute", {"alice"}), context),
                  "alice is already muted");
}

TEST(ModerationCommandTest, UnmuteYieldsAnUnmutingCommandForAMutedPlayer) {
    std::vector<CommandPlayer> const players = moderationPlayers(true);
    CommandReply const reply = runChatCommand(forcePlayerCommand("unmute", {"alice"}),
                                              modeContext(ModeKind::k_tdm, players));
    ASSERT_TRUE(reply.command.has_value());
    ASSERT_TRUE(std::holds_alternative<MuteCommand>(*reply.command));
    EXPECT_EQ(std::get<MuteCommand>(*reply.command).agent_id, 5u);
    EXPECT_FALSE(std::get<MuteCommand>(*reply.command).muted);
    EXPECT_EQ(reply.lines, (std::vector<std::string>{"unmuting alice"}));
}

TEST(ModerationCommandTest, UnmuteOfANotMutedPlayerIsRefused) {
    std::vector<CommandPlayer> const players = moderationPlayers(false);
    expectRefusal(runChatCommand(forcePlayerCommand("unmute", {"alice"}),
                                 modeContext(ModeKind::k_tdm, players)),
                  "alice is not muted");
}

TEST(ModerationCommandTest, TheHostTypesEachWordBare) {
    std::vector<CommandPlayer> const plain = moderationPlayers(false);
    std::vector<CommandPlayer> const muted = moderationPlayers(true);
    CommandReply const kickban =
        runChatCommand(cmd("kickban", {"alice"}), modeContext(ModeKind::k_tdm, plain));
    ASSERT_TRUE(kickban.command.has_value());
    EXPECT_TRUE(std::holds_alternative<KickBanCommand>(*kickban.command));
    CommandReply const mute =
        runChatCommand(cmd("mute", {"alice"}), modeContext(ModeKind::k_tdm, plain));
    ASSERT_TRUE(mute.command.has_value());
    EXPECT_TRUE(std::get<MuteCommand>(*mute.command).muted);
    CommandReply const unmute =
        runChatCommand(cmd("unmute", {"alice"}), modeContext(ModeKind::k_tdm, muted));
    ASSERT_TRUE(unmute.command.has_value());
    EXPECT_FALSE(std::get<MuteCommand>(*unmute.command).muted);
}

TEST(ModerationCommandTest, EachWordCanBeVotedWithItsQuestion) {
    std::vector<CommandPlayer> const plain = moderationPlayers(false);
    std::vector<CommandPlayer> const muted = moderationPlayers(true);

    CallVoteCommand const kickban = expectCall(
        runChatCommand(cmd("vote", {"kickban", "ali"}), voteContext(ModeKind::k_tdm, plain)));
    ASSERT_TRUE(std::holds_alternative<KickBanCommand>(kickban.proposal));
    EXPECT_EQ(std::get<KickBanCommand>(kickban.proposal).agent_id, 5u);
    EXPECT_EQ(kickban.question, "kickban alice");

    CallVoteCommand const mute = expectCall(
        runChatCommand(cmd("vote", {"mute", "ali"}), voteContext(ModeKind::k_tdm, plain)));
    ASSERT_TRUE(std::holds_alternative<MuteCommand>(mute.proposal));
    EXPECT_TRUE(std::get<MuteCommand>(mute.proposal).muted);
    EXPECT_EQ(mute.question, "mute alice");

    CallVoteCommand const unmute = expectCall(
        runChatCommand(cmd("vote", {"unmute", "ali"}), voteContext(ModeKind::k_tdm, muted)));
    ASSERT_TRUE(std::holds_alternative<MuteCommand>(unmute.proposal));
    EXPECT_FALSE(std::get<MuteCommand>(unmute.proposal).muted);
    EXPECT_EQ(unmute.question, "unmute alice");
}

TEST(ModerationCommandTest, AVoteOnARefusedTargetPassesTheRefusalThrough) {
    std::vector<CommandPlayer> const players = moderationPlayers(true);
    CommandContext const context = voteContext(ModeKind::k_tdm, players);
    expectRefusal(runChatCommand(cmd("vote", {"kickban", "hoster"}), context),
                  "cannot kick the host");
    expectRefusal(runChatCommand(cmd("vote", {"mute", "alice"}), context),
                  "alice is already muted");
}

TEST(ModerationCommandTest, TheHelpListsEachWord) {
    for (std::string_view word : {"kickban", "mute", "unmute"}) {
        EXPECT_TRUE(std::any_of(
            k_chat_command_help.begin(), k_chat_command_help.end(),
            [&](std::string_view line) { return line.find(word) != std::string_view::npos; }))
            << word;
    }
}

}  // namespace
}  // namespace unbound
