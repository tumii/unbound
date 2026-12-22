/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "src/unbound/server/chat_commands.hpp"
#include "src/unbound/server/server_command.hpp"
#include "src/unbound/world/chat.hpp"
#include "src/unbound/world/chat_command.hpp"
#include "src/unbound/world/command_grammar.hpp"
#include "unbound/game/game_mode.hpp"

// server/chat_commands.hpp's verb-first grammar: rights per form (bare, /force, /vote), the admin
// login and grant, /list, player numbers and /help against the dispatcher.
namespace unbound {
namespace {

constexpr std::array<CommandRights, 3> k_all_rights{CommandRights::k_player, CommandRights::k_admin,
                                                    CommandRights::k_host};

std::string rightsName(CommandRights rights) {
    switch (rights) {
        case CommandRights::k_player:
            return "k_player";
        case CommandRights::k_admin:
            return "k_admin";
        case CommandRights::k_host:
            return "k_host";
    }
    return "?";
}

ChatCommand cmd(std::string name, std::vector<std::string> args = {}) {
    ChatCommand c;
    c.name = std::move(name);
    c.args = std::move(args);
    return c;
}

CommandPlayer human(std::uint64_t id, std::string name, std::uint8_t team = 1) {
    return CommandPlayer{.agent_id = id, .name = std::move(name), .team = team};
}

std::vector<std::string> const k_maps{"cave", "drop", "dune"};
std::vector<CommandPlayer> const k_players = {
    CommandPlayer{.agent_id = 0, .name = "hoster", .team = 1, .is_host = true},
    human(5, "alice", 1),
    CommandPlayer{.agent_id = 6, .name = "adam", .team = 2, .is_admin = true},
    CommandPlayer{.agent_id = 9, .name = "bot_light", .team = 2, .is_bot = true},
};

constexpr std::uint64_t k_sender = 42;

CommandContext context(CommandRights rights, ModeKind kind = ModeKind::k_tdm,
                       std::string_view password = {}) {
    CommandContext c;
    c.map_names = k_maps;
    c.all_map_names = k_maps;
    c.players = k_players;
    c.rules = rulesFor(kind);
    c.sender = k_sender;
    c.rights = rights;
    c.admin_password = password;
    return c;
}

std::string mode(ModeKind kind) { return std::string(modeName(kind)); }

// Every line non-empty and within one chat message, and exactly one of the three documented
// shapes (never no lines and no command).
void expectWellFormed(CommandReply const& reply) {
    EXPECT_TRUE(!reply.lines.empty() || reply.command.has_value()) << "neither lines nor command";
    for (std::string const& line : reply.lines) {
        EXPECT_FALSE(line.empty());
        EXPECT_LE(line.size(), k_max_chat_text_bytes) << line;
    }
}

void expectRefusal(CommandReply const& reply, std::string const& line) {
    expectWellFormed(reply);
    EXPECT_FALSE(reply.command.has_value()) << line;
    ASSERT_EQ(reply.lines.size(), 1u) << line;
    EXPECT_EQ(reply.lines[0], line);
}

template <typename T>
T expectCommand(CommandReply const& reply) {
    expectWellFormed(reply);
    if (!reply.command || !std::holds_alternative<T>(*reply.command)) {
        ADD_FAILURE() << "wrong or no command";
        return T{};
    }
    return std::get<T>(*reply.command);
}

CallVoteCommand expectCall(CommandReply const& reply) {
    EXPECT_TRUE(reply.lines.empty());
    CallVoteCommand const call = expectCommand<CallVoteCommand>(reply);
    EXPECT_EQ(call.caller, k_sender);
    return call;
}

// The items of a listing, possibly wrapped over several lines: the prefix stripped, the lines
// joined by ", ", split on ", ".
std::vector<std::string> itemsOf(CommandReply const& reply, std::string const& prefix) {
    EXPECT_FALSE(reply.command.has_value());
    if (reply.lines.empty() || !reply.lines[0].starts_with(prefix)) {
        ADD_FAILURE() << "not a '" << prefix << "' listing";
        return {};
    }
    std::string joined = reply.lines[0].substr(prefix.size());
    for (std::size_t i = 1; i < reply.lines.size(); ++i) joined += ", " + reply.lines[i];
    std::vector<std::string> items;
    std::string_view rest = joined;
    while (true) {
        std::size_t const comma = rest.find(", ");
        items.emplace_back(rest.substr(0, comma));
        if (comma == std::string_view::npos) break;
        rest.remove_prefix(comma + 2);
    }
    return items;
}

// Plausible args for a word's change form, so the rights check is what decides.
std::vector<std::string> sampleArgs(std::string_view word) {
    if (word == "map" || word == "dev_test_map") return {"cave"};
    if (word == "mode") return {"ffa"};
    if (word == "bot") return {"spawn", "1", "1"};
    if (word == "restart") return {};
    if (word == "core") return {"adam"};  // adam is on DEEP, alice on CORE
    return {"alice"};
}

std::vector<CommandPlayer> const k_players_alice_muted = [] {
    std::vector<CommandPlayer> players = k_players;
    players[1].is_muted = true;
    return players;
}();

// tdm for every word but merc, which is a team only in a teamless mode; for unmute alice is muted.
CommandContext contextFor(std::string_view word, CommandRights rights) {
    CommandContext c = context(rights, word == "merc" ? ModeKind::k_ffa : ModeKind::k_tdm);
    if (word == "unmute") c.players = k_players_alice_muted;
    return c;
}

std::vector<std::string_view> namesWhere(bool (*pred)(CommandWord const&)) {
    std::vector<std::string_view> names;
    for (CommandWord const& w : k_command_words) {
        if (pred(w)) names.push_back(w.name);
    }
    return names;
}

std::vector<std::string> asStrings(std::vector<std::string_view> const& views) {
    return {views.begin(), views.end()};
}

// --- bare host words ----------------------------------------------------------------------------

TEST(BareHostWordTest, ANonHostIsToldToVoteOrForce) {
    for (CommandRights const rights : {CommandRights::k_player, CommandRights::k_admin}) {
        for (CommandWord const& w : k_command_words) {
            if (w.bare != BareUse::k_host) continue;
            std::string const word(w.name);
            SCOPED_TRACE(rightsName(rights) + " " + word);
            std::string const expected = w.votable
                                             ? "use /vote " + word + " or, as admin, /force " + word
                                             : "use /force " + word + " as admin";
            expectRefusal(runChatCommand(cmd(word, sampleArgs(word)), context(rights)), expected);
        }
    }
}

TEST(BareHostWordTest, BareBotByANonHostNamesForceAsAdmin) {
    expectRefusal(runChatCommand(cmd("bot", {"spawn", "1", "1"}), context(CommandRights::k_player)),
                  "use /force bot as admin");
}

TEST(BareHostWordTest, TheHostRunsEveryChangeFormBare) {
    CommandContext const host = context(CommandRights::k_host);
    EXPECT_EQ(expectCommand<ChangeMapCommand>(runChatCommand(cmd("map", {"cave"}), host)).stem,
              "cave");
    EXPECT_EQ(expectCommand<SetModeCommand>(runChatCommand(cmd("mode", {"ffa"}), host)).kind,
              ModeKind::k_ffa);
    (void)expectCommand<RestartCommand>(runChatCommand(cmd("restart"), host));
    EXPECT_EQ(expectCommand<KickCommand>(runChatCommand(cmd("kick", {"alice"}), host)).agent_id,
              5u);
    EXPECT_EQ(expectCommand<SpectateCommand>(runChatCommand(cmd("spec", {"alice"}), host)).agent_id,
              5u);
    MoveTeamCommand const deep =
        expectCommand<MoveTeamCommand>(runChatCommand(cmd("deep", {"alice"}), host));
    EXPECT_EQ(deep.agent_id, 5u);
    EXPECT_EQ(deep.team, 2);
    (void)expectCommand<SpawnBotsCommand>(runChatCommand(cmd("bot", {"spawn", "1", "1"}), host));
    EXPECT_EQ(
        expectCommand<ChangeMapCommand>(runChatCommand(cmd("dev_test_map", {"dune"}), host)).stem,
        "dune");
}

TEST(BareHostWordTest, DevTestMapWithoutArgsListsForAnyRights) {
    for (CommandRights const rights : k_all_rights) {
        SCOPED_TRACE(rightsName(rights));
        CommandReply const reply = runChatCommand(cmd("dev_test_map"), context(rights));
        EXPECT_EQ(itemsOf(reply, "maps: "), k_maps);
    }
}

// --- /force -------------------------------------------------------------------------------------

TEST(ForceRightsTest, APlayerIsRefusedWhateverFollows) {
    std::vector<std::vector<std::string>> const forms = {
        {}, {"restart"}, {"kick", "bot_light"}, {"zzz"}, {"help"}, {"admin", "alice"}, {"ready"}};
    for (std::vector<std::string> const& args : forms) {
        SCOPED_TRACE(args.empty() ? "<none>" : args[0]);
        expectRefusal(runChatCommand(cmd("force", args), context(CommandRights::k_player)),
                      "/force needs admin: /admin <password>");
    }
}

TEST(ForceRightsTest, AnAdminOrTheHostKicksABot) {
    for (CommandRights const rights : {CommandRights::k_admin, CommandRights::k_host}) {
        SCOPED_TRACE(rightsName(rights));
        KickCommand const kick = expectCommand<KickCommand>(
            runChatCommand(cmd("force", {"kick", "bot_light"}), context(rights)));
        EXPECT_EQ(kick.agent_id, 9u);
    }
}

TEST(ForceRightsTest, NoArgsListExactlyTheListedForcibleWords) {
    std::vector<std::string> const forcible =
        asStrings(namesWhere([](CommandWord const& w) { return w.forcible && w.listed; }));
    for (CommandRights const rights : {CommandRights::k_admin, CommandRights::k_host}) {
        CommandReply const reply = runChatCommand(cmd("force"), context(rights));
        ASSERT_EQ(reply.lines.size(), 2u);
        EXPECT_EQ(reply.lines[0], "usage: /force <command> [<args>]");
        CommandReply const listing{{reply.lines[1]}, std::nullopt};
        EXPECT_EQ(itemsOf(listing, "commands: "), forcible);
    }
}

TEST(ForceRightsTest, EveryNonForcibleWordTakesNoForce) {
    for (CommandWord const& w : k_command_words) {
        if (w.forcible) continue;
        std::string const word(w.name);
        expectRefusal(runChatCommand(cmd("force", {word}), context(CommandRights::k_admin)),
                      word + " takes no /force");
    }
}

TEST(ForceRightsTest, AWordWithNoRowIsUnknown) {
    for (char const* word : {"zzz", "vote", "force", "team"}) {
        expectRefusal(runChatCommand(cmd("force", {word}), context(CommandRights::k_admin)),
                      std::string("unknown command /force ") + word + "; see /list commands");
    }
}

TEST(ForceRightsTest, EveryForcibleWordRunsItsChangeForm) {
    for (CommandWord const& w : k_command_words) {
        if (!w.forcible || w.name == "ready" || w.name == "admin") continue;
        std::string const word(w.name);
        std::vector<std::string> args = {word};
        for (std::string& a : sampleArgs(word)) args.push_back(std::move(a));
        CommandReply const reply =
            runChatCommand(cmd("force", args), contextFor(word, CommandRights::k_admin));
        expectWellFormed(reply);
        EXPECT_TRUE(reply.command.has_value()) << word;
        EXPECT_FALSE(reply.lines.empty()) << word;
    }
}

// --- /vote --------------------------------------------------------------------------------------

TEST(VoteRightsTest, EveryVotableWordCallsAVoteFromAnyRights) {
    for (CommandRights const rights : k_all_rights) {
        for (CommandWord const& w : k_command_words) {
            if (!w.votable) continue;
            std::string const word(w.name);
            SCOPED_TRACE(rightsName(rights) + " " + word);
            std::vector<std::string> args = {word};
            for (std::string& a : sampleArgs(word)) args.push_back(std::move(a));
            (void)expectCall(runChatCommand(cmd("vote", args), contextFor(word, rights)));
        }
    }
}

TEST(VoteRightsTest, EveryNonVotableWordCannotBeVoted) {
    for (CommandRights const rights : k_all_rights) {
        for (CommandWord const& w : k_command_words) {
            if (w.votable) continue;
            std::string const word(w.name);
            SCOPED_TRACE(rightsName(rights) + " " + word);
            expectRefusal(runChatCommand(cmd("vote", {word, "alice"}), context(rights)),
                          word + " cannot be voted");
        }
    }
}

TEST(VoteRightsTest, AWordWithNoRowIsUnknown) {
    expectRefusal(runChatCommand(cmd("vote", {"zzz"}), context(CommandRights::k_player)),
                  "unknown command /vote zzz; see /list commands");
}

TEST(VoteRightsTest, NoArgsListExactlyTheListedVotableWords) {
    std::vector<std::string> const votable =
        asStrings(namesWhere([](CommandWord const& w) { return w.votable && w.listed; }));
    CommandReply const reply = runChatCommand(cmd("vote"), context(CommandRights::k_player));
    ASSERT_EQ(reply.lines.size(), 2u);
    EXPECT_EQ(reply.lines[0], "usage: /vote <command> [<args>]");
    EXPECT_EQ(itemsOf(CommandReply{{reply.lines[1]}, std::nullopt}, "commands: "), votable);
}

TEST(VoteRightsTest, AModeVoteProposesSetMode) {
    CallVoteCommand const call =
        expectCall(runChatCommand(cmd("vote", {"mode", "ffa"}), context(CommandRights::k_player)));
    ASSERT_TRUE(std::holds_alternative<SetModeCommand>(call.proposal));
    EXPECT_EQ(std::get<SetModeCommand>(call.proposal).kind, ModeKind::k_ffa);
    EXPECT_EQ(call.question, "mode " + mode(ModeKind::k_ffa));
}

TEST(VoteRightsTest, AModeAndMapVoteAsksAsAMapVote) {
    CallVoteCommand const call = expectCall(
        runChatCommand(cmd("vote", {"mode", "ffa", "cave"}), context(CommandRights::k_player)));
    ASSERT_TRUE(std::holds_alternative<ChangeMapCommand>(call.proposal));
    EXPECT_EQ(std::get<ChangeMapCommand>(call.proposal).stem, "cave");
    EXPECT_EQ(std::get<ChangeMapCommand>(call.proposal).mode, ModeKind::k_ffa);
    EXPECT_EQ(call.question, "map cave (" + mode(ModeKind::k_ffa) + ")");
}

TEST(VoteRightsTest, ARestartVoteProposesRestart) {
    CallVoteCommand const call =
        expectCall(runChatCommand(cmd("vote", {"restart"}), context(CommandRights::k_player)));
    EXPECT_TRUE(std::holds_alternative<RestartCommand>(call.proposal));
    EXPECT_EQ(call.question, "restart the match");
}

TEST(VoteRightsTest, PlayerVotesAskTheDocumentedQuestions) {
    CommandContext const c = context(CommandRights::k_player);
    EXPECT_EQ(expectCall(runChatCommand(cmd("vote", {"kick", "alice"}), c)).question, "kick alice");
    EXPECT_EQ(expectCall(runChatCommand(cmd("vote", {"spec", "alice"}), c)).question,
              "move alice to spectators");
    EXPECT_EQ(expectCall(runChatCommand(cmd("vote", {"deep", "alice"}), c)).question,
              "move alice to DEEP");
}

// --- map and mode change forms ------------------------------------------------------------------

TEST(MapModeFormTest, NoArgsOrThreeArgsGiveUsage) {
    CommandContext const host = context(CommandRights::k_host);
    expectRefusal(runChatCommand(cmd("map"), host), "usage: /map <map> [<mode>]");
    expectRefusal(runChatCommand(cmd("map", {"cave", "tdm", "x"}), host),
                  "usage: /map <map> [<mode>]");
    expectRefusal(runChatCommand(cmd("mode"), host), "usage: /mode <mode> [<map>]");
    expectRefusal(runChatCommand(cmd("mode", {"tdm", "cave", "x"}), host),
                  "usage: /mode <mode> [<map>]");
}

TEST(MapModeFormTest, OneMapArgKeepsTheModeAndNamesIt) {
    CommandReply const reply = runChatCommand(cmd("map", {"cav"}), context(CommandRights::k_host));
    ChangeMapCommand const change = expectCommand<ChangeMapCommand>(reply);
    EXPECT_EQ(change.stem, "cave");
    EXPECT_FALSE(change.mode.has_value());
    EXPECT_EQ(reply.lines,
              (std::vector<std::string>{"changing map to cave (" + mode(ModeKind::k_tdm) + ")"}));
}

TEST(MapModeFormTest, TheRunningModeLeavesTheModeUnset) {
    CommandReply const reply =
        runChatCommand(cmd("map", {"cave", mode(ModeKind::k_tdm)}), context(CommandRights::k_host));
    EXPECT_FALSE(expectCommand<ChangeMapCommand>(reply).mode.has_value());
    EXPECT_EQ(reply.lines,
              (std::vector<std::string>{"changing map to cave (" + mode(ModeKind::k_tdm) + ")"}));
}

TEST(MapModeFormTest, MapThenModeEqualsModeThenMap) {
    CommandContext const host = context(CommandRights::k_host);
    CommandReply const by_map = runChatCommand(cmd("map", {"cave", "ffa"}), host);
    CommandReply const by_mode = runChatCommand(cmd("mode", {"ffa", "cave"}), host);
    ChangeMapCommand const a = expectCommand<ChangeMapCommand>(by_map);
    ChangeMapCommand const b = expectCommand<ChangeMapCommand>(by_mode);
    EXPECT_EQ(a.stem, "cave");
    EXPECT_EQ(a.mode, ModeKind::k_ffa);
    EXPECT_EQ(b.stem, a.stem);
    EXPECT_EQ(b.mode, a.mode);
    EXPECT_EQ(by_mode.lines, by_map.lines);
    EXPECT_EQ(by_map.lines,
              (std::vector<std::string>{"changing map to cave (" + mode(ModeKind::k_ffa) + ")"}));
}

TEST(MapModeFormTest, ModeAndTheRunningModeWithAMapLeavesItUnset) {
    ChangeMapCommand const change = expectCommand<ChangeMapCommand>(runChatCommand(
        cmd("mode", {mode(ModeKind::k_tdm), "drop"}), context(CommandRights::k_host)));
    EXPECT_EQ(change.stem, "drop");
    EXPECT_FALSE(change.mode.has_value());
}

TEST(MapModeFormTest, OneModeArgSetsItEvenWhenRunning) {
    CommandReply const reply =
        runChatCommand(cmd("mode", {mode(ModeKind::k_tdm)}), context(CommandRights::k_host));
    EXPECT_EQ(expectCommand<SetModeCommand>(reply).kind, ModeKind::k_tdm);
    EXPECT_EQ(reply.lines, (std::vector<std::string>{"changing mode to " + mode(ModeKind::k_tdm)}));
}

TEST(MapModeFormTest, SeveralOrNoMapMatches) {
    CommandContext const host = context(CommandRights::k_host);
    for (ChatCommand const& c : {cmd("map", {"d"}), cmd("mode", {"ffa", "d"})}) {
        CommandReply const several = runChatCommand(c, host);
        EXPECT_FALSE(several.command.has_value());
        ASSERT_FALSE(several.lines.empty());
        EXPECT_TRUE(several.lines[0].starts_with("matches: ")) << several.lines[0];
        EXPECT_NE(several.lines[0].find("drop"), std::string::npos);
        EXPECT_NE(several.lines[0].find("dune"), std::string::npos);
    }
    expectRefusal(runChatCommand(cmd("map", {"zzz"}), host), "no map matches 'zzz'");
    expectRefusal(runChatCommand(cmd("mode", {"ffa", "zzz"}), host), "no map matches 'zzz'");
}

TEST(MapModeFormTest, NoModeMatch) {
    CommandContext const host = context(CommandRights::k_host);
    expectRefusal(runChatCommand(cmd("mode", {"zzz"}), host), "no mode matches 'zzz'");
    expectRefusal(runChatCommand(cmd("map", {"cave", "zzz"}), host), "no mode matches 'zzz'");
}

TEST(MapModeFormTest, SeveralModeMatchesListThem) {
    // A one-letter needle shared by at least two offered modes, found from the table.
    std::vector<std::string> const names = commandModeNames();
    std::string needle;
    for (char ch = 'a'; ch <= 'z' && needle.empty(); ++ch) {
        int hits = 0;
        bool exact = false;
        for (std::string const& n : names) {
            if (n.find(ch) != std::string::npos) ++hits;
            if (n == std::string(1, ch)) exact = true;
        }
        if (hits >= 2 && !exact) needle = std::string(1, ch);
    }
    ASSERT_FALSE(needle.empty()) << "test setup: no shared letter among the offered modes";
    for (ChatCommand const& c : {cmd("mode", {needle}), cmd("map", {"cave", needle})}) {
        CommandReply const reply = runChatCommand(c, context(CommandRights::k_host));
        EXPECT_FALSE(reply.command.has_value());
        ASSERT_FALSE(reply.lines.empty());
        EXPECT_TRUE(reply.lines[0].starts_with("matches: ")) << reply.lines[0];
    }
}

// --- player change forms ------------------------------------------------------------------------

TEST(PlayerFormTest, EveryPlayerWordWithoutArgsGivesItsUsage) {
    for (char const* word : {"kick", "spec", "merc", "core", "deep"}) {
        expectRefusal(runChatCommand(cmd(word), context(CommandRights::k_host)),
                      std::string("usage: /") + word + " <player>");
    }
}

TEST(PlayerFormTest, TheHostCannotBeKicked) {
    expectRefusal(runChatCommand(cmd("kick", {"hoster"}), context(CommandRights::k_host)),
                  "cannot kick the host");
}

TEST(PlayerFormTest, ABotCannotSpectate) {
    expectRefusal(runChatCommand(cmd("spec", {"bot_light"}), context(CommandRights::k_host)),
                  "bots cannot spectate; kick them instead");
}

TEST(PlayerFormTest, ABotMayBeMovedToAnotherTeam) {
    MoveTeamCommand const move = expectCommand<MoveTeamCommand>(
        runChatCommand(cmd("core", {"bot_light"}), context(CommandRights::k_host)));
    EXPECT_EQ(move.agent_id, 9u);
    EXPECT_EQ(move.team, 1);
}

TEST(PlayerFormTest, AnUnplayableTeamIsRefusedUnderTwoTeamsAndUnderNone) {
    expectRefusal(runChatCommand(cmd("merc", {"alice"}), context(CommandRights::k_host)),
                  "MERC is not a team in " + mode(ModeKind::k_tdm));
    ASSERT_EQ(rulesFor(ModeKind::k_ffa).team_count, 0) << "test setup";
    for (char const* word : {"core", "deep"}) {
        expectRefusal(
            runChatCommand(cmd(word, {"alice"}), context(CommandRights::k_host, ModeKind::k_ffa)),
            std::string(word == std::string("core") ? "CORE" : "DEEP") + " is not a team in " +
                mode(ModeKind::k_ffa));
    }
}

TEST(PlayerFormTest, AnUnresolvedNeedleAnswersResolvePlayer) {
    expectRefusal(runChatCommand(cmd("kick", {"zzz"}), context(CommandRights::k_host)),
                  "no player matches 'zzz'");
}

TEST(PlayerFormTest, ANumberAddressesThePlayer) {
    CommandReply const reply = runChatCommand(cmd("kick", {"#5"}), context(CommandRights::k_host));
    EXPECT_EQ(expectCommand<KickCommand>(reply).agent_id, 5u);
    EXPECT_EQ(reply.lines, (std::vector<std::string>{"kicking alice"}));
}

// --- /admin login -------------------------------------------------------------------------------

TEST(AdminLoginTest, NoArgsGiveUsage) {
    for (CommandRights const rights : k_all_rights) {
        expectRefusal(runChatCommand(cmd("admin"), context(rights, ModeKind::k_tdm, "pw")),
                      "usage: /admin <password>");
    }
}

TEST(AdminLoginTest, TheHostIsTheHost) {
    expectRefusal(
        runChatCommand(cmd("admin", {"pw"}), context(CommandRights::k_host, ModeKind::k_tdm, "pw")),
        "you are the host");
}

TEST(AdminLoginTest, AnAdminIsAlreadyAdmin) {
    expectRefusal(runChatCommand(cmd("admin", {"pw"}),
                                 context(CommandRights::k_admin, ModeKind::k_tdm, "pw")),
                  "you are already admin");
}

TEST(AdminLoginTest, AnEmptyPasswordTurnsTheLoginOff) {
    expectRefusal(runChatCommand(cmd("admin", {"pw"}), context(CommandRights::k_player)),
                  "admin login is off");
}

TEST(AdminLoginTest, TheRightPasswordGrantsTheSenderWithNoLines) {
    CommandReply const reply = runChatCommand(
        cmd("admin", {"pw"}), context(CommandRights::k_player, ModeKind::k_tdm, "pw"));
    EXPECT_TRUE(reply.lines.empty());
    EXPECT_EQ(expectCommand<GrantAdminCommand>(reply).agent_id, k_sender);
}

TEST(AdminLoginTest, AWrongCaseIsAWrongPassword) {
    expectRefusal(runChatCommand(cmd("admin", {"PW"}),
                                 context(CommandRights::k_player, ModeKind::k_tdm, "pw")),
                  "wrong admin password");
    expectRefusal(runChatCommand(cmd("admin", {"nope"}),
                                 context(CommandRights::k_player, ModeKind::k_tdm, "pw")),
                  "wrong admin password");
}

TEST(AdminLoginTest, ArgsAreJoinedBySingleSpaces) {
    CommandReply const inner =
        runChatCommand(cmd("admin", {"open", "sesame"}),
                       context(CommandRights::k_player, ModeKind::k_tdm, "open sesame"));
    EXPECT_EQ(expectCommand<GrantAdminCommand>(inner).agent_id, k_sender);
    expectRefusal(runChatCommand(cmd("admin", {"open", "sesame"}),
                                 context(CommandRights::k_player, ModeKind::k_tdm, "open  sesame")),
                  "wrong admin password");
}

TEST(AdminLoginTest, TheChecksRunInTheirDocumentedOrder) {
    // no args before rights; k_host before k_admin and before an empty password; k_admin before
    // an empty password; an empty password before the compare.
    expectRefusal(runChatCommand(cmd("admin"), context(CommandRights::k_host)),
                  "usage: /admin <password>");
    expectRefusal(runChatCommand(cmd("admin", {"x"}), context(CommandRights::k_host)),
                  "you are the host");
    expectRefusal(runChatCommand(cmd("admin", {"x"}), context(CommandRights::k_admin)),
                  "you are already admin");
    expectRefusal(runChatCommand(cmd("admin", {"x"}), context(CommandRights::k_player)),
                  "admin login is off");
}

// --- adminLogin ---------------------------------------------------------------------------------

void expectLoginRefused(AdminAnswer const& answer, std::string const& line) {
    EXPECT_FALSE(answer.granted) << line;
    EXPECT_EQ(answer.line, line);
}

TEST(AdminLoginRuleTest, EachRefusalHasItsLine) {
    expectLoginRefused(adminLogin({}, false, "pw"), "usage: /admin <password>");
    expectLoginRefused(adminLogin({"pw"}, true, "pw"), "you are already admin");
    expectLoginRefused(adminLogin({"pw"}, false, ""), "admin login is off");
    expectLoginRefused(adminLogin({"nope"}, false, "pw"), "wrong admin password");
    expectLoginRefused(adminLogin({"PW"}, false, "pw"), "wrong admin password");
}

TEST(AdminLoginRuleTest, TheChecksRunInTheirDocumentedOrder) {
    expectLoginRefused(adminLogin({}, true, ""), "usage: /admin <password>");
    expectLoginRefused(adminLogin({"x"}, true, ""), "you are already admin");
    expectLoginRefused(adminLogin({"x"}, true, "pw"), "you are already admin");
    expectLoginRefused(adminLogin({""}, false, ""), "admin login is off");
}

TEST(AdminLoginRuleTest, TheRightPasswordIsGrantedWithAnEmptyLine) {
    AdminAnswer const answer = adminLogin({"pw"}, false, "pw");
    EXPECT_TRUE(answer.granted);
    EXPECT_EQ(answer.line, "");
}

TEST(AdminLoginRuleTest, ArgsAreJoinedBySingleSpaces) {
    EXPECT_TRUE(adminLogin({"open", "sesame"}, false, "open sesame").granted);
    expectLoginRefused(adminLogin({"open", "sesame"}, false, "open  sesame"),
                       "wrong admin password");
    expectLoginRefused(adminLogin({"open", "sesame"}, false, "opensesame"), "wrong admin password");
    expectLoginRefused(adminLogin({"open"}, false, "open sesame"), "wrong admin password");
}

// --- /force admin -------------------------------------------------------------------------------

TEST(ForceAdminTest, NoArgsGiveUsage) {
    expectRefusal(runChatCommand(cmd("force", {"admin"}), context(CommandRights::k_host)),
                  "usage: /force admin <player>");
}

TEST(ForceAdminTest, BotsHostAndAdminsAreRefused) {
    CommandContext const host = context(CommandRights::k_host);
    expectRefusal(runChatCommand(cmd("force", {"admin", "bot_light"}), host),
                  "bots cannot be admin");
    expectRefusal(runChatCommand(cmd("force", {"admin", "hoster"}), host), "hoster is the host");
    expectRefusal(runChatCommand(cmd("force", {"admin", "adam"}), host), "adam is already admin");
}

TEST(ForceAdminTest, GrantsAPlayer) {
    for (CommandRights const rights : {CommandRights::k_admin, CommandRights::k_host}) {
        CommandReply const reply = runChatCommand(cmd("force", {"admin", "ali"}), context(rights));
        EXPECT_EQ(expectCommand<GrantAdminCommand>(reply).agent_id, 5u);
        EXPECT_EQ(reply.lines, (std::vector<std::string>{"making alice admin"}));
    }
}

TEST(ForceAdminTest, AnUnresolvedNeedleAnswersResolvePlayer) {
    expectRefusal(runChatCommand(cmd("force", {"admin", "zzz"}), context(CommandRights::k_host)),
                  "no player matches 'zzz'");
}

// --- /list --------------------------------------------------------------------------------------

TEST(ListCommandTest, NoArgsNameTheLists) {
    expectRefusal(runChatCommand(cmd("list"), context(CommandRights::k_player)),
                  "lists: commands, maps, modes, players, preambles, settings");
}

TEST(ListCommandTest, CommandsAreTheListedRowsInTableOrder) {
    std::vector<std::string> const listed =
        asStrings(namesWhere([](CommandWord const& w) { return w.listed; }));
    EXPECT_EQ(itemsOf(runChatCommand(cmd("list", {"commands"}), context(CommandRights::k_player)),
                      "commands: "),
              listed);
}

TEST(ListCommandTest, MapsModesPlayersAndPreambles) {
    CommandContext const c = context(CommandRights::k_player);
    EXPECT_EQ(itemsOf(runChatCommand(cmd("list", {"maps"}), c), "maps: "), k_maps);
    EXPECT_EQ(itemsOf(runChatCommand(cmd("list", {"modes"}), c),
                      "mode: " + mode(ModeKind::k_tdm) + "; modes: "),
              commandModeNames());
    EXPECT_EQ(itemsOf(runChatCommand(cmd("list", {"players"}), c), "players: "),
              (std::vector<std::string>{"#0 hoster", "#5 alice", "#6 adam", "#9 bot_light"}));
    EXPECT_EQ(itemsOf(runChatCommand(cmd("list", {"preambles"}), c), "preambles: "),
              (std::vector<std::string>{"vote", "force"}));
}

TEST(ListCommandTest, AListNameMatchesByAnyPart) {
    EXPECT_EQ(runChatCommand(cmd("list", {"pla"}), context(CommandRights::k_player)).lines,
              runChatCommand(cmd("list", {"players"}), context(CommandRights::k_player)).lines);
}

TEST(ListCommandTest, AnAmbiguousListNameListsTheMatches) {
    CommandReply const reply = runChatCommand(cmd("list", {"s"}), context(CommandRights::k_player));
    EXPECT_FALSE(reply.command.has_value());
    ASSERT_FALSE(reply.lines.empty());
    EXPECT_TRUE(reply.lines[0].starts_with("matches: ")) << reply.lines[0];
}

TEST(ListCommandTest, AnUnknownListName) {
    expectRefusal(runChatCommand(cmd("list", {"zzz"}), context(CommandRights::k_player)),
                  "no list matches 'zzz'");
}

TEST(ListCommandTest, AFilterKeepsTheMatchingItems) {
    CommandContext const c = context(CommandRights::k_player);
    EXPECT_EQ(itemsOf(runChatCommand(cmd("list", {"players", "ali"}), c), "players: "),
              (std::vector<std::string>{"#5 alice"}));
    EXPECT_EQ(itemsOf(runChatCommand(cmd("list", {"maps", "d"}), c), "maps: "),
              (std::vector<std::string>{"drop", "dune"}));
}

TEST(ListCommandTest, AFilterThatKeepsNothingSaysSo) {
    expectRefusal(runChatCommand(cmd("list", {"players", "zzz"}), context(CommandRights::k_player)),
                  "no players entry matches 'zzz'");
}

TEST(ListCommandTest, ThreeArgsGiveUsage) {
    expectRefusal(runChatCommand(cmd("list", {"maps", "c", "x"}), context(CommandRights::k_player)),
                  "usage: /list [<what> [<filter>]]");
}

TEST(ListCommandTest, ALongListCarriesThePrefixOnTheFirstLineOnly) {
    std::vector<std::string> maps;
    for (int i = 0; i < 40; ++i) maps.push_back("map_number_" + std::to_string(i));
    CommandContext c = context(CommandRights::k_player);
    c.map_names = maps;
    CommandReply const reply = runChatCommand(cmd("list", {"maps"}), c);
    EXPECT_FALSE(reply.command.has_value());
    ASSERT_GE(reply.lines.size(), 2u);
    EXPECT_TRUE(reply.lines[0].starts_with("maps: "));
    std::string joined = reply.lines[0].substr(6);
    for (std::size_t i = 1; i < reply.lines.size(); ++i) {
        EXPECT_FALSE(reply.lines[i].starts_with("maps: ")) << reply.lines[i];
        EXPECT_LE(reply.lines[i].size(), k_max_chat_text_bytes);
        joined += reply.lines[i];
    }
    for (std::string const& m : maps) {
        EXPECT_NE(joined.find(m), std::string::npos) << m << " lost or split";
    }
}

TEST(ListCommandTest, AnEmptyListIsJustThePrefix) {
    CommandContext c = context(CommandRights::k_player);
    c.map_names = {};
    CommandReply const reply = runChatCommand(cmd("list", {"maps"}), c);
    EXPECT_FALSE(reply.command.has_value());
    ASSERT_EQ(reply.lines.size(), 1u);
    EXPECT_EQ(reply.lines[0], "maps: ");
}

// --- player numbers -----------------------------------------------------------------------------

std::vector<CommandPlayer> const k_numbered = {
    CommandPlayer{.agent_id = 0, .name = "hoster", .is_host = true},
    human(5, "alice"),
    human(3, "agent77"),
    human(123456789, "nine"),
};

TEST(ResolvePlayerNumberTest, DigitsOrHashDigitsPickThatId) {
    for (char const* needle : {"5", "#5", "05"}) {
        EXPECT_EQ(resolvePlayer(k_numbered, needle).agent_id, 5u) << needle;
    }
    EXPECT_EQ(resolvePlayer(k_numbered, "#123456789").agent_id, 123456789u);
}

TEST(ResolvePlayerNumberTest, IdZeroIsTheListedHost) {
    EXPECT_EQ(resolvePlayer(k_numbered, "0").agent_id, 0u);
    EXPECT_EQ(resolvePlayer(k_numbered, "#0").agent_id, 0u);
}

TEST(ResolvePlayerNumberTest, ANumberNoPlayerHasFallsBackToNames) {
    EXPECT_EQ(resolvePlayer(k_numbered, "77").agent_id, 3u) << "agent77 by name";
    PlayerResolution const none = resolvePlayer(k_numbered, "88");
    EXPECT_FALSE(none.agent_id.has_value());
    EXPECT_EQ(none.lines, (std::vector<std::string>{"no player matches '88'"}));
}

TEST(ResolvePlayerNumberTest, OtherShapesAreNames) {
    for (char const* needle : {"##5", "#", "0000000005", "+5", "5x"}) {
        PlayerResolution const r = resolvePlayer(k_numbered, needle);
        EXPECT_FALSE(r.agent_id.has_value()) << needle;
        EXPECT_EQ(r.lines,
                  (std::vector<std::string>{std::string("no player matches '") + needle + "'"}));
    }
}

TEST(ResolvePlayerNumberTest, ANameThatLooksLikeAHashNumberStillMatchesByName) {
    std::vector<CommandPlayer> const players = {human(1, "x##5x")};
    EXPECT_EQ(resolvePlayer(players, "##5").agent_id, 1u);
}

// --- /help --------------------------------------------------------------------------------------

TEST(HelpGrammarTest, EverySlashWordInHelpIsKnownToEveryRights) {
    std::vector<std::string> words;
    for (std::string_view const line : k_chat_command_help) {
        std::size_t at = 0;
        while ((at = line.find('/', at)) != std::string_view::npos) {
            ++at;
            std::size_t end = at;
            while (end < line.size() && line[end] != ' ') ++end;
            std::string_view token = line.substr(at, end - at);
            std::size_t start = 0;
            while (start <= token.size()) {
                std::size_t const bar = token.find('|', start);
                std::string_view part = token.substr(start, bar - start);
                if (part.starts_with('/')) part.remove_prefix(1);
                while (!part.empty() && !std::isalnum(static_cast<unsigned char>(part.back())) &&
                       part.back() != '_')
                    part.remove_suffix(1);
                if (!part.empty()) words.emplace_back(part);
                if (bar == std::string_view::npos) break;
                start = bar + 1;
            }
        }
    }
    for (char const* named : {"help",    "list",   "map",  "mode", "restart", "kick",  "spec",
                              "merc",    "core",   "deep", "bot",  "force",   "admin", "ready",
                              "forfeit", "record", "vote", "y",    "yes",     "n",     "no"}) {
        EXPECT_NE(std::find(words.begin(), words.end(), named), words.end()) << named;
    }
    for (CommandRights const rights : k_all_rights) {
        for (std::string const& word : words) {
            CommandReply const reply = runChatCommand(cmd(word), context(rights));
            for (std::string const& l : reply.lines) {
                EXPECT_EQ(l.find("unknown command"), std::string::npos)
                    << rightsName(rights) << " /" << word << ": " << l;
            }
        }
    }
}

// --- the reply shape over every form ------------------------------------------------------------

TEST(ReplyShapeTest, EveryFormUnderEveryRightsIsExactlyOneShape) {
    std::vector<ChatCommand> commands = {cmd("help"),
                                         cmd("list"),
                                         cmd("list", {"s"}),
                                         cmd("list", {"players", "zzz"}),
                                         cmd("admin"),
                                         cmd("admin", {"pw"}),
                                         cmd("admin", {"no"}),
                                         cmd("zzz"),
                                         cmd("force"),
                                         cmd("vote"),
                                         cmd("y"),
                                         cmd("no")};
    for (CommandWord const& w : k_command_words) {
        std::string const word(w.name);
        commands.push_back(cmd(word));
        commands.push_back(cmd(word, sampleArgs(word)));
        for (char const* pre : {"force", "vote"}) {
            std::vector<std::string> args = {word};
            commands.push_back(cmd(pre, args));
            for (std::string& a : sampleArgs(word)) args.push_back(std::move(a));
            commands.push_back(cmd(pre, args));
        }
    }
    for (CommandRights const rights : k_all_rights) {
        for (std::string_view const pw : {std::string_view{}, std::string_view{"pw"}}) {
            for (ChatCommand const& c : commands) {
                SCOPED_TRACE(rightsName(rights) + " /" + c.name +
                             (c.args.empty() ? "" : " " + c.args[0]));
                expectWellFormed(runChatCommand(c, context(rights, ModeKind::k_tdm, pw)));
            }
        }
    }
}

}  // namespace
}  // namespace unbound
