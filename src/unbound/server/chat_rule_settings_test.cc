/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <algorithm>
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
#include "unbound/game/rule_settings.hpp"

// server/chat_commands.hpp's contract for rule setting words, /list settings and mode presets.
namespace unbound {
namespace {

constexpr std::uint64_t k_sender = 42;
std::vector<std::string> const k_maps{"cave", "drop"};
constexpr CommandRights k_all_rights[] = {CommandRights::k_player, CommandRights::k_admin,
                                          CommandRights::k_host};

ChatCommand cmd(std::string name, std::vector<std::string> args = {}) {
    ChatCommand c;
    c.name = std::move(name);
    c.args = std::move(args);
    return c;
}

CommandContext context(CommandRights rights, ModeKind kind = ModeKind::k_tdm) {
    CommandContext c;
    c.map_names = k_maps;
    c.all_map_names = k_maps;
    c.rules = rulesFor(kind);
    c.rights = rights;
    c.sender = k_sender;
    return c;
}

RuleSetting const& setting(std::string_view key) {
    RuleSetting const* row = findRuleSetting(key);
    EXPECT_NE(row, nullptr) << key;
    return row != nullptr ? *row : k_rule_settings.front();
}

std::int64_t running(CommandContext const& c, RuleSetting const& s) {
    return ruleSettingValue(c.rules, s);
}

/// A value of `s` within its range that differs from `v`.
std::int64_t otherThan(RuleSetting const& s, std::int64_t v) { return v == s.max ? s.min : s.max; }

std::string text(RuleSetting const& s, std::int64_t v) { return ruleSettingText(s, v); }

std::string usage(RuleSetting const& s) {
    std::string const key(s.key);
    if (s.kind == RuleSettingKind::k_bool) return "usage: /" + key + " true|false";
    return "usage: /" + key + " " + std::to_string(s.min) + ".." + std::to_string(s.max);
}

void expectRefusal(CommandReply const& reply, std::string const& line) {
    EXPECT_FALSE(reply.command.has_value()) << line;
    ASSERT_EQ(reply.lines.size(), 1u) << line;
    EXPECT_EQ(reply.lines[0], line);
}

void expectSet(CommandReply const& reply, std::string_view key, std::int64_t value) {
    EXPECT_TRUE(reply.lines.empty());
    ASSERT_TRUE(reply.command.has_value());
    ASSERT_TRUE(std::holds_alternative<SetRuleSettingCommand>(*reply.command));
    SetRuleSettingCommand const& set = std::get<SetRuleSettingCommand>(*reply.command);
    EXPECT_EQ(set.key, key);
    EXPECT_EQ(set.value, value);
}

/// The items of a wrapped listing: `prefix` dropped from the first line, every line split on ", ".
std::vector<std::string> items(std::vector<std::string> const& lines, std::string_view prefix) {
    std::vector<std::string> out;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        std::string_view line = lines[i];
        if (i == 0) {
            EXPECT_TRUE(line.starts_with(prefix)) << line;
            line.remove_prefix(std::min(prefix.size(), line.size()));
        }
        while (!line.empty()) {
            std::size_t const comma = line.find(", ");
            std::string_view item = line.substr(0, comma);
            while (!item.empty() && (item.back() == ',' || item.back() == ' '))
                item.remove_suffix(1);
            if (!item.empty()) out.emplace_back(item);
            if (comma == std::string_view::npos) break;
            line.remove_prefix(comma + 2);
        }
    }
    return out;
}

std::string settingItem(CommandContext const& c, RuleSetting const& s) {
    return std::string(s.key) + " " + text(s, running(c, s));
}

// --- the setting word table -----------------------------------------------------------------

TEST(SettingWordTest, NoSettingKeyIsACommandWordOrAPreamble) {
    for (RuleSetting const& s : k_rule_settings) {
        EXPECT_EQ(findCommandWord(s.key), nullptr) << s.key;
        for (std::string_view pre : k_command_preambles) EXPECT_NE(s.key, pre);
    }
}

// --- bare, no arg ---------------------------------------------------------------------------

TEST(SettingWordTest, BareWithoutAnArgReportsTheRunningValueForAnyRights) {
    for (CommandRights const rights : k_all_rights) {
        CommandContext const c = context(rights);
        for (RuleSetting const& s : k_rule_settings) {
            expectRefusal(runChatCommand(cmd(std::string(s.key)), c),
                          std::string(s.key) + " is " + text(s, running(c, s)));
        }
    }
}

TEST(SettingWordTest, BareWithoutAnArgNamesAStoredValueThatDiffers) {
    CommandContext c = context(CommandRights::k_player);
    RuleSetting const& s = setting("score_limit");
    std::int64_t const stored = otherThan(s, running(c, s));
    c.rule_overlay[std::string(s.key)] = stored;
    expectRefusal(
        runChatCommand(cmd("score_limit"), c),
        "score_limit is " + text(s, running(c, s)) + " (next map: " + text(s, stored) + ")");
}

TEST(SettingWordTest, BareWithoutAnArgOmitsAStoredValueEqualToTheRunningOne) {
    CommandContext c = context(CommandRights::k_player);
    RuleSetting const& s = setting("score_limit");
    c.rule_overlay[std::string(s.key)] = running(c, s);
    expectRefusal(runChatCommand(cmd("score_limit"), c),
                  "score_limit is " + text(s, running(c, s)));
}

// --- one arg, by rights and form --------------------------------------------------------------

TEST(SettingWordTest, TheHostSetsAValueBareWithNoLines) {
    CommandContext const c = context(CommandRights::k_host);
    RuleSetting const& s = setting("score_limit");
    std::int64_t const v = otherThan(s, running(c, s));
    expectSet(runChatCommand(cmd("score_limit", {std::to_string(v)}), c), "score_limit", v);
}

TEST(SettingWordTest, OthersTypingAValueBareAreToldToVoteOrForce) {
    for (CommandRights const rights : {CommandRights::k_player, CommandRights::k_admin}) {
        CommandContext const c = context(rights);
        RuleSetting const& s = setting("score_limit");
        expectRefusal(
            runChatCommand(cmd("score_limit", {std::to_string(otherThan(s, running(c, s)))}), c),
            "use /vote score_limit or, as admin, /force score_limit");
    }
}

TEST(SettingWordTest, ForceNeedsAdmin) {
    CommandContext const c = context(CommandRights::k_player);
    RuleSetting const& s = setting("score_limit");
    expectRefusal(
        runChatCommand(cmd("force", {"score_limit", std::to_string(otherThan(s, running(c, s)))}),
                       c),
        "/force needs admin: /admin <password>");
}

TEST(SettingWordTest, AdminAndHostForceAValueWithNoLines) {
    for (CommandRights const rights : {CommandRights::k_admin, CommandRights::k_host}) {
        CommandContext const c = context(rights);
        RuleSetting const& s = setting("friendly_fire");
        std::int64_t const v = otherThan(s, running(c, s));
        expectSet(runChatCommand(cmd("force", {"friendly_fire", v != 0 ? "on" : "off"}), c),
                  "friendly_fire", v);
    }
}

TEST(SettingWordTest, TheForcedWordIsCaseInsensitive) {
    CommandContext const c = context(CommandRights::k_admin);
    RuleSetting const& s = setting("score_limit");
    std::int64_t const v = otherThan(s, running(c, s));
    expectSet(runChatCommand(cmd("force", {"SCORE_LIMIT", std::to_string(v)}), c), "score_limit",
              v);
}

TEST(SettingWordTest, AnyoneVotesAValueWithASetQuestion) {
    for (CommandRights const rights : k_all_rights) {
        CommandContext const c = context(rights);
        RuleSetting const& s = setting("score_limit");
        std::int64_t const v = otherThan(s, running(c, s));
        CommandReply const reply =
            runChatCommand(cmd("vote", {"score_limit", std::to_string(v)}), c);
        EXPECT_TRUE(reply.lines.empty());
        ASSERT_TRUE(reply.command.has_value());
        ASSERT_TRUE(std::holds_alternative<CallVoteCommand>(*reply.command));
        CallVoteCommand const& call = std::get<CallVoteCommand>(*reply.command);
        EXPECT_EQ(call.caller, k_sender);
        EXPECT_EQ(call.question, "set score_limit to " + text(s, v));
        ASSERT_TRUE(std::holds_alternative<SetRuleSettingCommand>(call.proposal));
        EXPECT_EQ(std::get<SetRuleSettingCommand>(call.proposal).key, "score_limit");
        EXPECT_EQ(std::get<SetRuleSettingCommand>(call.proposal).value, v);
    }
}

TEST(SettingWordTest, AVoteOnAnAlreadySetValuePassesTheRefusalThrough) {
    CommandContext const c = context(CommandRights::k_player);
    RuleSetting const& s = setting("score_limit");
    std::string const now = text(s, running(c, s));
    expectRefusal(runChatCommand(cmd("vote", {"score_limit", now}), c),
                  "score_limit is already " + now);
}

// --- usage ------------------------------------------------------------------------------------

TEST(SettingWordTest, NoArgAfterForceOrVoteAnswersTheUsage) {
    CommandContext const c = context(CommandRights::k_host);
    for (RuleSetting const& s : k_rule_settings) {
        expectRefusal(runChatCommand(cmd("force", {std::string(s.key)}), c), usage(s));
        expectRefusal(runChatCommand(cmd("vote", {std::string(s.key)}), c), usage(s));
    }
}

TEST(SettingWordTest, TwoArgsAnswerTheUsageInEveryForm) {
    CommandContext const c = context(CommandRights::k_host);
    for (RuleSetting const& s : k_rule_settings) {
        std::string const key(s.key);
        std::string const v = std::to_string(s.min);
        expectRefusal(runChatCommand(cmd(key, {v, v}), c), usage(s));
        expectRefusal(runChatCommand(cmd("force", {key, v, v}), c), usage(s));
        expectRefusal(runChatCommand(cmd("vote", {key, v, v}), c), usage(s));
    }
}

TEST(SettingWordTest, TwoArgsAnswerTheUsageEvenForAPlayerTypingBare) {
    CommandContext const c = context(CommandRights::k_player);
    RuleSetting const& s = setting("score_limit");
    expectRefusal(runChatCommand(cmd("score_limit", {"1", "2"}), c), usage(s));
}

// --- integer range ----------------------------------------------------------------------------

TEST(SettingWordTest, IntegerRowsAcceptTheirBoundsAndRefuseJustOutside) {
    for (RuleSetting const& s : k_rule_settings) {
        if (s.kind != RuleSettingKind::k_integer) continue;
        CommandContext c = context(CommandRights::k_host);
        ASSERT_GT(s.max - s.min, 1) << s.key << ": test setup needs a value strictly inside";
        // A stored value strictly inside the range, so neither bound is "already".
        c.rule_overlay[std::string(s.key)] = s.min + 1;
        std::string const key(s.key);
        expectSet(runChatCommand(cmd(key, {std::to_string(s.min)}), c), key, s.min);
        expectSet(runChatCommand(cmd(key, {std::to_string(s.max)}), c), key, s.max);
        expectRefusal(runChatCommand(cmd(key, {std::to_string(s.min - 1)}), c), usage(s));
        expectRefusal(runChatCommand(cmd(key, {std::to_string(s.max + 1)}), c), usage(s));
    }
}

TEST(SettingWordTest, AMalformedIntegerAnswersTheUsage) {
    CommandContext const c = context(CommandRights::k_host);
    RuleSetting const& s = setting("score_limit");
    for (std::string const bad : {"+1", "1.0", "0x1", "ten", "on"}) {
        expectRefusal(runChatCommand(cmd("score_limit", {bad}), c), usage(s));
    }
}

// --- bool row ---------------------------------------------------------------------------------

TEST(SettingWordTest, ABoolRowTakesOnOffTrueFalseAndRefusesOne) {
    CommandContext const c = context(CommandRights::k_host);
    RuleSetting const& s = setting("friendly_fire");
    ASSERT_EQ(s.kind, RuleSettingKind::k_bool);
    std::int64_t const now = running(c, s);
    for (auto const& [word, value] : {std::pair<std::string, std::int64_t>{"on", 1},
                                      {"true", 1},
                                      {"off", 0},
                                      {"false", 0},
                                      {"ON", 1},
                                      {"False", 0}}) {
        CommandReply const reply = runChatCommand(cmd("friendly_fire", {word}), c);
        if (value == now) {
            expectRefusal(reply, "friendly_fire is already " + text(s, value));
        } else {
            expectSet(reply, "friendly_fire", value);
        }
    }
    expectRefusal(runChatCommand(cmd("friendly_fire", {"1"}), c), usage(s));
    expectRefusal(runChatCommand(cmd("friendly_fire", {"yes"}), c), usage(s));
}

// --- already ----------------------------------------------------------------------------------

TEST(SettingWordTest, TheRunningValueIsAlreadySetWithNothingStored) {
    CommandContext const c = context(CommandRights::k_host);
    RuleSetting const& s = setting("score_limit");
    std::string const now = text(s, running(c, s));
    expectRefusal(runChatCommand(cmd("score_limit", {now}), c), "score_limit is already " + now);
}

TEST(SettingWordTest, TheStoredValueIsAlreadySet) {
    CommandContext c = context(CommandRights::k_host);
    RuleSetting const& s = setting("score_limit");
    std::int64_t const stored = otherThan(s, running(c, s));
    c.rule_overlay["score_limit"] = stored;
    expectRefusal(runChatCommand(cmd("score_limit", {std::to_string(stored)}), c),
                  "score_limit is already " + text(s, stored));
}

TEST(SettingWordTest, TheRunningValueIsAcceptedWhileADifferentOneIsStored) {
    CommandContext c = context(CommandRights::k_host);
    RuleSetting const& s = setting("score_limit");
    std::int64_t const now = running(c, s);
    c.rule_overlay["score_limit"] = otherThan(s, now);
    expectSet(runChatCommand(cmd("score_limit", {std::to_string(now)}), c), "score_limit", now);
}

// --- /list settings ---------------------------------------------------------------------------

TEST(ListSettingsTest, WithNothingStoredEveryRowShowsItsRunningValueInOrder) {
    CommandContext const c = context(CommandRights::k_player);
    CommandReply const reply = runChatCommand(cmd("list", {"settings"}), c);
    EXPECT_FALSE(reply.command.has_value());
    for (std::string const& line : reply.lines) EXPECT_LE(line.size(), k_max_chat_text_bytes);
    std::vector<std::string> expected;
    for (RuleSetting const& s : k_rule_settings) expected.push_back(settingItem(c, s));
    EXPECT_EQ(items(reply.lines, "settings: "), expected);
}

TEST(ListSettingsTest, OnlyAStoredValueThatDiffersIsMarked) {
    CommandContext c = context(CommandRights::k_player);
    RuleSetting const& same = setting("warmup_s");
    RuleSetting const& differs = setting("score_limit");
    std::int64_t const next = otherThan(differs, running(c, differs));
    c.rule_overlay[std::string(same.key)] = running(c, same);
    c.rule_overlay[std::string(differs.key)] = next;
    CommandReply const reply = runChatCommand(cmd("list", {"settings"}), c);
    std::vector<std::string> expected;
    for (RuleSetting const& s : k_rule_settings) {
        std::string item = settingItem(c, s);
        if (s.key == differs.key) item += " (next map: " + text(s, next) + ")";
        expected.push_back(item);
    }
    EXPECT_EQ(items(reply.lines, "settings: "), expected);
}

TEST(ListSettingsTest, AFilterMatchesKeyPartsAndKeepsTheFullItems) {
    CommandContext c = context(CommandRights::k_player);
    RuleSetting const& holder = setting("flag_kill_holder");
    std::int64_t const next = otherThan(holder, running(c, holder));
    c.rule_overlay[std::string(holder.key)] = next;
    CommandReply const reply = runChatCommand(cmd("list", {"settings", "flag_kill"}), c);
    EXPECT_FALSE(reply.command.has_value());
    std::vector<std::string> expected;
    for (RuleSetting const& s : k_rule_settings) {
        if (s.key.find("flag_kill") == std::string_view::npos) continue;
        std::string item = settingItem(c, s);
        if (s.key == holder.key) item += " (next map: " + text(s, next) + ")";
        expected.push_back(item);
    }
    ASSERT_GE(expected.size(), 2u) << "test setup: the filter should keep several rows";
    EXPECT_EQ(items(reply.lines, "settings: "), expected);
}

TEST(ListSettingsTest, AFilterMatchingNoKeySaysSo) {
    expectRefusal(
        runChatCommand(cmd("list", {"settings", "zzz"}), context(CommandRights::k_player)),
        "no settings entry matches 'zzz'");
}

// --- mode presets -----------------------------------------------------------------------------

CommandContext runningPreset(ModePreset const& p) {
    CommandContext c = context(CommandRights::k_host, p.kind);
    c.running_preset = std::string(p.name);
    return c;
}

TEST(ModePresetCommandTest, ModeWithEachPresetSetsItsKindAndName) {
    for (ModePreset const& p : k_mode_presets) {
        CommandReply const reply = runChatCommand(cmd("mode", {std::string(p.name)}),
                                                  context(CommandRights::k_host, ModeKind::k_roam));
        ASSERT_TRUE(reply.command.has_value()) << p.name;
        SetModeCommand const& set = std::get<SetModeCommand>(*reply.command);
        EXPECT_EQ(set.kind, p.kind);
        EXPECT_EQ(set.preset, std::optional<std::string>(p.name));
        EXPECT_EQ(reply.lines, std::vector<std::string>{"changing mode to " + std::string(p.name)});
    }
}

TEST(ModePresetCommandTest, AModeWithoutAPresetCarriesNoPreset) {
    CommandReply const reply = runChatCommand(cmd("mode", {std::string(modeName(ModeKind::k_ctf))}),
                                              context(CommandRights::k_host, ModeKind::k_roam));
    ASSERT_TRUE(reply.command.has_value());
    EXPECT_FALSE(std::get<SetModeCommand>(*reply.command).preset.has_value());
}

TEST(ModePresetCommandTest, MapWithEachPresetCarriesItsKindAndName) {
    for (ModePreset const& p : k_mode_presets) {
        CommandReply const reply = runChatCommand(cmd("map", {"cave", std::string(p.name)}),
                                                  context(CommandRights::k_host, ModeKind::k_roam));
        ASSERT_TRUE(reply.command.has_value()) << p.name;
        ChangeMapCommand const& change = std::get<ChangeMapCommand>(*reply.command);
        EXPECT_EQ(change.stem, "cave");
        EXPECT_EQ(change.mode, std::optional<ModeKind>(p.kind));
        EXPECT_EQ(change.preset, std::optional<std::string>(p.name));
        EXPECT_EQ(reply.lines,
                  std::vector<std::string>{"changing map to cave (" + std::string(p.name) + ")"});
    }
}

TEST(ModePresetCommandTest, MapWithTheRunningPresetLeavesTheModeUnset) {
    for (ModePreset const& p : k_mode_presets) {
        CommandReply const reply =
            runChatCommand(cmd("map", {"cave", std::string(p.name)}), runningPreset(p));
        ASSERT_TRUE(reply.command.has_value()) << p.name;
        ChangeMapCommand const& change = std::get<ChangeMapCommand>(*reply.command);
        EXPECT_FALSE(change.mode.has_value());
        EXPECT_FALSE(change.preset.has_value());
        EXPECT_EQ(reply.lines,
                  std::vector<std::string>{"changing map to cave (" + std::string(p.name) + ")"});
    }
}

TEST(ModePresetCommandTest, ThePlainModeDiffersFromARunningPresetOfItsKind) {
    for (ModePreset const& p : k_mode_presets) {
        CommandReply const reply =
            runChatCommand(cmd("map", {"cave", std::string(modeName(p.kind))}), runningPreset(p));
        ASSERT_TRUE(reply.command.has_value()) << p.name;
        ChangeMapCommand const& change = std::get<ChangeMapCommand>(*reply.command);
        EXPECT_EQ(change.mode, std::optional<ModeKind>(p.kind));
        EXPECT_FALSE(change.preset.has_value());
    }
}

TEST(ModePresetCommandTest, APresetDiffersFromItsRunningPlainKind) {
    for (ModePreset const& p : k_mode_presets) {
        CommandReply const reply = runChatCommand(cmd("map", {"cave", std::string(p.name)}),
                                                  context(CommandRights::k_host, p.kind));
        ASSERT_TRUE(reply.command.has_value()) << p.name;
        ChangeMapCommand const& change = std::get<ChangeMapCommand>(*reply.command);
        EXPECT_EQ(change.mode, std::optional<ModeKind>(p.kind));
        EXPECT_EQ(change.preset, std::optional<std::string>(p.name));
    }
}

TEST(ModePresetCommandTest, ListModesNamesTheRunningPreset) {
    for (ModePreset const& p : k_mode_presets) {
        CommandReply const reply = runChatCommand(cmd("list", {"modes"}), runningPreset(p));
        ASSERT_FALSE(reply.lines.empty());
        EXPECT_TRUE(reply.lines[0].starts_with("mode: " + std::string(p.name) + "; modes: "))
            << reply.lines[0];
    }
}

TEST(ModePresetCommandTest, AMapVoteWithoutAModeNamesTheRunningPreset) {
    for (ModePreset const& p : k_mode_presets) {
        CommandReply const reply = runChatCommand(cmd("vote", {"map", "cave"}), runningPreset(p));
        ASSERT_TRUE(reply.command.has_value()) << p.name;
        EXPECT_EQ(std::get<CallVoteCommand>(*reply.command).question,
                  "map cave (" + std::string(p.name) + ")");
    }
}

TEST(ModePresetCommandTest, ATeamRefusalNamesTheRunningPreset) {
    for (ModePreset const& p : k_mode_presets) {
        CommandContext const c = runningPreset(p);
        if (c.rules.team_count != 0) continue;
        expectRefusal(runChatCommand(cmd("core", {"anyone"}), c),
                      "CORE is not a team in " + std::string(p.name));
        return;
    }
    GTEST_SKIP() << "no preset of a teamless mode";
}

}  // namespace
}  // namespace unbound
