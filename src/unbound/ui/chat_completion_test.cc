/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/ui/chat_completion.hpp"

#include <gtest/gtest.h>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "src/unbound/world/chat.hpp"
#include "src/unbound/world/command_grammar.hpp"
#include "unbound/game/rule_settings.hpp"

namespace unbound::ui {
namespace {

using Strings = std::vector<std::string>;

class ChatCompletionTest : public ::testing::Test {
   protected:
    CompletionLists lists() const { return {m_maps, m_modes, m_players}; }
    Strings candidates(std::string_view line) const { return completionCandidates(line, lists()); }
    std::string tab(std::string_view line) { return completeChatLine(line, lists(), m_cycle); }

    Strings m_maps{"arena", "arena_two", "dunes"};
    Strings m_modes{"ctf", "duel"};
    Strings m_players{"Bob", "alice", "Carol"};
    std::optional<CompletionCycle> m_cycle;
};

Strings firstWords() {
    Strings out;
    for (CommandWord const& row : k_command_words) {
        if (row.listed) out.emplace_back(row.name);
    }
    for (RuleSetting const& setting : k_rule_settings) out.emplace_back(setting.key);
    for (std::string_view pre : k_command_preambles) out.emplace_back(pre);
    return out;
}

Strings listNames() {
    Strings out;
    for (std::string_view name : k_command_lists) out.emplace_back(name);
    return out;
}

// -- completionCandidates ----------------------------------------------------------------------

TEST_F(ChatCompletionTest, AnEmptyLineOffersPlayers) { EXPECT_EQ(candidates(""), m_players); }

TEST_F(ChatCompletionTest, ALonePrefixOffersPlayers) { EXPECT_EQ(candidates("/"), m_players); }

TEST_F(ChatCompletionTest, APlainChatLineOffersPlayers) {
    EXPECT_EQ(candidates("hello wor"), m_players);
}

TEST_F(ChatCompletionTest,
       TheFirstWordOffersListedCommandsThenSettingsThenPreamblesForEveryPrefix) {
    EXPECT_EQ(candidates("/m"), firstWords());
    EXPECT_EQ(candidates("!m"), firstWords());
    EXPECT_EQ(candidates("\\m"), firstWords());
}

TEST_F(ChatCompletionTest, AfterVoteTheVotableListedRowsThenSettingsInTableOrder) {
    Strings expected;
    for (CommandWord const& row : k_command_words) {
        if (row.listed && row.votable) expected.emplace_back(row.name);
    }
    ASSERT_FALSE(expected.empty());
    for (RuleSetting const& setting : k_rule_settings) expected.emplace_back(setting.key);
    EXPECT_EQ(candidates("/vote "), expected);
}

TEST_F(ChatCompletionTest, AfterForceTheForcibleListedRowsThenSettingsInTableOrder) {
    Strings expected;
    for (CommandWord const& row : k_command_words) {
        if (row.listed && row.forcible) expected.emplace_back(row.name);
    }
    ASSERT_FALSE(expected.empty());
    for (RuleSetting const& setting : k_rule_settings) expected.emplace_back(setting.key);
    EXPECT_EQ(candidates("/force "), expected);
    EXPECT_EQ(candidates("!FORCE k"), expected);
}

TEST_F(ChatCompletionTest, MapTakesAMapThenAMode) {
    EXPECT_EQ(candidates("/map "), m_maps);
    EXPECT_EQ(candidates("/map x "), m_modes);
}

TEST_F(ChatCompletionTest, ModeTakesAModeThenAMap) {
    EXPECT_EQ(candidates("/mode "), m_modes);
    EXPECT_EQ(candidates("/mode x "), m_maps);
}

TEST_F(ChatCompletionTest, AThirdArgumentOfMapOffersNothing) {
    EXPECT_TRUE(candidates("/map x y ").empty());
}

TEST_F(ChatCompletionTest, KickOffersPlayersForEveryWord) {
    EXPECT_EQ(candidates("/kick "), m_players);
    EXPECT_EQ(candidates("/kick two words "), m_players);
}

TEST_F(ChatCompletionTest, AdminTakesAPlayerOnlyAfterForce) {
    EXPECT_EQ(candidates("/force admin "), m_players);
    EXPECT_TRUE(candidates("/admin ").empty());
}

TEST_F(ChatCompletionTest, ListTakesAListNameThenThatListsItems) {
    EXPECT_EQ(candidates("/list "), listNames());
    EXPECT_EQ(candidates("/list maps "), m_maps);
    EXPECT_EQ(candidates("/list pla "), m_players);
}

TEST_F(ChatCompletionTest, AnAmbiguousListNameOffersNothing) {
    EXPECT_TRUE(candidates("/list s ").empty());
}

TEST_F(ChatCompletionTest, AnUnknownCommandWordOffersNothing) {
    EXPECT_TRUE(candidates("/frobnicate ").empty());
}

// -- completeChatLine --------------------------------------------------------------------------

TEST_F(ChatCompletionTest, NoMatchLeavesTheLineAndNoCycle) {
    EXPECT_EQ(tab("/map zzz"), "/map zzz");
    EXPECT_FALSE(m_cycle.has_value());
}

TEST_F(ChatCompletionTest, AUniqueMatchReplacesTheWordAndKeepsThePrefix) {
    EXPECT_EQ(tab("!resta"), "!restart");
    EXPECT_FALSE(m_cycle.has_value());
    EXPECT_EQ(tab("/map du"), "/map dunes");
    EXPECT_FALSE(m_cycle.has_value());
}

TEST_F(ChatCompletionTest, AnExactMatchWinsOverLongerNamesContainingIt) {
    EXPECT_EQ(tab("/map ARENA"), "/map arena");
    EXPECT_FALSE(m_cycle.has_value());
}

TEST_F(ChatCompletionTest, MatchingIgnoresCaseAndUsesTheCandidatesSpelling) {
    EXPECT_EQ(tab("hi bO"), "hi Bob");
    EXPECT_EQ(tab("/map TWO"), "/map arena_two");
}

TEST_F(ChatCompletionTest, TrailingWhitespaceLeavesTheLine) {
    EXPECT_EQ(tab("/map "), "/map ");
    EXPECT_FALSE(m_cycle.has_value());
}

TEST_F(ChatCompletionTest, SeveralMatchesCycleThroughEachThenTheTypedWord) {
    m_maps = {"a_one", "b_one", "c_one", "dunes"};
    std::string line = tab("/map one");
    EXPECT_EQ(line, "/map a_one");
    ASSERT_TRUE(m_cycle.has_value());
    line = tab(line);
    EXPECT_EQ(line, "/map b_one");
    line = tab(line);
    EXPECT_EQ(line, "/map c_one");
    line = tab(line);
    EXPECT_EQ(line, "/map one");
    line = tab(line);
    EXPECT_EQ(line, "/map a_one");
}

TEST_F(ChatCompletionTest, AnEditBetweenTabsRestartsFromTheNewWord) {
    m_maps = {"a_one", "b_one", "c_one", "b_two"};
    EXPECT_EQ(tab("/map one"), "/map a_one");
    std::string const line = tab("/map b_");
    EXPECT_EQ(line, "/map b_one");
    ASSERT_TRUE(m_cycle.has_value());
    EXPECT_EQ(tab(line), "/map b_two");
    EXPECT_EQ(tab("/map b_two"), "/map b_");
}

TEST_F(ChatCompletionTest, ACompletionBeyondTheChatCapLeavesTheLineAndClearsTheCycle) {
    m_maps = {"a_one", "b_one"};
    (void)tab("/map one");
    ASSERT_TRUE(m_cycle.has_value());
    m_players = {"Zed1"};
    // head + " " + "Zed1" is one byte over the cap.
    std::string const line = std::string(k_max_chat_text_bytes - 4, 'a') + " Z";
    EXPECT_EQ(tab(line), line);
    EXPECT_FALSE(m_cycle.has_value());
}

TEST_F(ChatCompletionTest, ACompletionExactlyAtTheChatCapIsReturned) {
    m_players = {"Zed1"};
    std::string const head(k_max_chat_text_bytes - 5, 'a');
    std::string const done = tab(head + " Z");
    EXPECT_EQ(done, head + " Zed1");
    EXPECT_EQ(done.size(), k_max_chat_text_bytes);
}

// -- rule setting words -------------------------------------------------------------------------

Strings settingKeys() {
    Strings out;
    for (RuleSetting const& setting : k_rule_settings) out.emplace_back(setting.key);
    return out;
}

TEST_F(ChatCompletionTest, ListSettingsOffersEveryKeyInTableOrder) {
    EXPECT_EQ(candidates("/list settings "), settingKeys());
    EXPECT_EQ(candidates("/list sett "), settingKeys());
}

TEST_F(ChatCompletionTest, ASettingWordFollowedByASpaceOffersNothing) {
    for (RuleSetting const& setting : k_rule_settings) {
        std::string const key(setting.key);
        EXPECT_TRUE(candidates("/" + key + " ").empty()) << key;
        EXPECT_TRUE(candidates("/vote " + key + " ").empty()) << key;
        EXPECT_TRUE(candidates("!force " + key + " ").empty()) << key;
    }
}

TEST_F(ChatCompletionTest, AUniqueSettingKeyPartCompletesAsTheFirstWordAndAfterAPreamble) {
    EXPECT_EQ(tab("/score_l"), "/score_limit");
    EXPECT_FALSE(m_cycle.has_value());
    EXPECT_EQ(tab("/vote friendly"), "/vote friendly_fire");
    EXPECT_EQ(tab("/force flag_ret"), "/force flag_return_s");
    EXPECT_EQ(tab("/list settings warm"), "/list settings warmup_s");
}

}  // namespace
}  // namespace unbound::ui
