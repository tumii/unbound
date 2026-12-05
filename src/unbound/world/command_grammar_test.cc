/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/command_grammar.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "unbound/game/game_mode.hpp"
#include "unbound/game/offered_modes.hpp"
#include "unbound/game/rule_settings.hpp"

// world/command_grammar.hpp's contract: the command word table, its byte-exact lookup and the
// offered mode names.
namespace unbound {
namespace {

using Args = std::array<CommandArg, 2>;
constexpr Args k_none{CommandArg::k_none, CommandArg::k_none};
constexpr Args k_player{CommandArg::k_player, CommandArg::k_none};

TEST(CommandGrammarTest, TheWordsAreInListOrder) {
    std::vector<std::string_view> const expected = {
        "help",    "list",   "map",  "mode", "restart", "kick", "kickban",     "spec",
        "merc",    "core",   "deep", "mute", "unmute",  "bot",  "admin",       "ready",
        "forfeit", "record", "y",    "yes",  "n",       "no",   "dev_test_map"};
    ASSERT_EQ(k_command_words.size(), expected.size());
    for (std::size_t i = 0; i < expected.size(); ++i) {
        EXPECT_EQ(k_command_words[i].name, expected[i]) << i;
    }
}

TEST(CommandGrammarTest, EveryTableNameIsFoundAsItsOwnRow) {
    for (CommandWord const& word : k_command_words) {
        CommandWord const* found = findCommandWord(word.name);
        ASSERT_NE(found, nullptr) << word.name;
        EXPECT_EQ(found, &word) << word.name;
    }
}

TEST(CommandGrammarTest, PreamblesEmptyOtherCaseAndPartsAreNotWords) {
    for (std::string_view const name : {"vote", "force", "", "MAP", "Map", "ma", "maps", "x"}) {
        EXPECT_EQ(findCommandWord(name), nullptr) << name;
    }
}

TEST(CommandGrammarTest, HostWordsAreForcibleAndVotableAsTheTableSays) {
    for (std::string_view const name :
         {"map", "mode", "restart", "kick", "spec", "merc", "core", "deep"}) {
        CommandWord const* w = findCommandWord(name);
        ASSERT_NE(w, nullptr) << name;
        EXPECT_EQ(w->bare, BareUse::k_host) << name;
        EXPECT_TRUE(w->forcible) << name;
        EXPECT_TRUE(w->votable) << name;
        EXPECT_TRUE(w->listed) << name;
    }
    for (std::string_view const name : {"bot", "dev_test_map"}) {
        CommandWord const* w = findCommandWord(name);
        ASSERT_NE(w, nullptr) << name;
        EXPECT_EQ(w->bare, BareUse::k_host) << name;
        EXPECT_TRUE(w->forcible) << name;
        EXPECT_FALSE(w->votable) << name;
    }
    EXPECT_TRUE(findCommandWord("bot")->listed);
    EXPECT_FALSE(findCommandWord("dev_test_map")->listed);
}

TEST(CommandGrammarTest, AnyoneWordsAndTheirPreambles) {
    for (std::string_view const name : {"admin", "ready"}) {
        CommandWord const* w = findCommandWord(name);
        ASSERT_NE(w, nullptr) << name;
        EXPECT_EQ(w->bare, BareUse::k_anyone) << name;
        EXPECT_TRUE(w->forcible) << name;
        EXPECT_FALSE(w->votable) << name;
        EXPECT_TRUE(w->listed) << name;
    }
    for (std::string_view const name :
         {"help", "list", "forfeit", "record", "y", "yes", "n", "no"}) {
        CommandWord const* w = findCommandWord(name);
        ASSERT_NE(w, nullptr) << name;
        EXPECT_EQ(w->bare, BareUse::k_anyone) << name;
        EXPECT_FALSE(w->forcible) << name;
        EXPECT_FALSE(w->votable) << name;
        EXPECT_TRUE(w->listed) << name;
    }
}

TEST(CommandGrammarTest, ArgumentKindsFollowTheTable) {
    EXPECT_EQ(findCommandWord("map")->bare_args, (Args{CommandArg::k_map, CommandArg::k_mode}));
    EXPECT_EQ(findCommandWord("map")->preamble_args, (Args{CommandArg::k_map, CommandArg::k_mode}));
    EXPECT_EQ(findCommandWord("mode")->bare_args, (Args{CommandArg::k_mode, CommandArg::k_map}));
    EXPECT_EQ(findCommandWord("mode")->preamble_args,
              (Args{CommandArg::k_mode, CommandArg::k_map}));
    EXPECT_EQ(findCommandWord("list")->bare_args,
              (Args{CommandArg::k_list_name, CommandArg::k_list_filter}));
    for (std::string_view const name : {"kick", "spec", "merc", "core", "deep"}) {
        EXPECT_EQ(findCommandWord(name)->bare_args, k_player) << name;
        EXPECT_EQ(findCommandWord(name)->preamble_args, k_player) << name;
    }
    EXPECT_EQ(findCommandWord("admin")->bare_args, k_none) << "a password is no argument kind";
    EXPECT_EQ(findCommandWord("admin")->preamble_args, k_player);
    EXPECT_EQ(findCommandWord("dev_test_map")->bare_args[0], CommandArg::k_map);
    for (std::string_view const name :
         {"help", "restart", "bot", "ready", "forfeit", "record", "y", "yes", "n", "no"}) {
        EXPECT_EQ(findCommandWord(name)->bare_args, k_none) << name;
    }
}

TEST(CommandGrammarTest, PreamblesAndListsInOrder) {
    EXPECT_EQ(k_command_preambles[0], "vote");
    EXPECT_EQ(k_command_preambles[1], "force");
    std::vector<std::string_view> const lists(k_command_lists.begin(), k_command_lists.end());
    EXPECT_EQ(lists, (std::vector<std::string_view>{"commands", "maps", "modes", "players",
                                                    "preambles", "settings"}));
}

TEST(CommandModeNamesTest, AreTheOfferedModesInEnumOrder) {
    std::vector<std::string> expected;
    for (ModeKind const kind : k_all_mode_kinds) {
        if (isOfferedMode(kind)) expected.emplace_back(modeName(kind));
    }
    ASSERT_FALSE(expected.empty()) << "test setup: no offered mode";
    for (ModePreset const& preset : k_mode_presets) {
        if (isOfferedMode(preset.kind)) expected.emplace_back(preset.name);
    }
    EXPECT_EQ(commandModeNames(), expected);
}

TEST(CommandModeNamesTest, NoHiddenModeIsNamed) {
    std::vector<std::string> const names = commandModeNames();
    for (ModeKind const kind : k_all_mode_kinds) {
        if (isOfferedMode(kind)) continue;
        for (std::string const& name : names) EXPECT_NE(name, modeName(kind));
    }
}

}  // namespace
}  // namespace unbound
