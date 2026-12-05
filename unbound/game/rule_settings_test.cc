/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/game/rule_settings.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "unbound/game/game_mode.hpp"

namespace unbound {
namespace {

RuleSetting const& row(std::string_view key) {
    RuleSetting const* found = findRuleSetting(key);
    EXPECT_NE(found, nullptr) << key;
    return *found;
}

TEST(RuleSettingsTest, FindRuleSettingReturnsTheRowOfEachKey) {
    for (RuleSetting const& setting : k_rule_settings) {
        EXPECT_EQ(findRuleSetting(setting.key), &setting) << setting.key;
    }
}

TEST(RuleSettingsTest, FindRuleSettingRejectsEmptyCaseVariantAndPrefix) {
    EXPECT_EQ(findRuleSetting(""), nullptr);
    EXPECT_EQ(findRuleSetting("Score_Limit"), nullptr);
    EXPECT_EQ(findRuleSetting("score"), nullptr);
}

TEST(RuleSettingsTest, FindModePresetReturnsEachPresetAndRejectsOthers) {
    for (ModePreset const& preset : k_mode_presets) {
        EXPECT_EQ(findModePreset(preset.name), &preset) << preset.name;
    }
    EXPECT_EQ(findModePreset(""), nullptr);
    EXPECT_EQ(findModePreset("Rabbit"), nullptr);
    EXPECT_EQ(findModePreset("rab"), nullptr);
}

TEST(RuleSettingsTest, ParseIntegerAcceptsTheRangeEndsAndRejectsJustOutside) {
    for (RuleSetting const& setting : k_rule_settings) {
        if (setting.kind != RuleSettingKind::k_integer) continue;
        EXPECT_EQ(parseRuleSettingValue(setting, std::to_string(setting.min)), setting.min)
            << setting.key;
        EXPECT_EQ(parseRuleSettingValue(setting, std::to_string(setting.max)), setting.max)
            << setting.key;
        EXPECT_EQ(parseRuleSettingValue(setting, std::to_string(setting.min - 1)), std::nullopt)
            << setting.key;
        EXPECT_EQ(parseRuleSettingValue(setting, std::to_string(setting.max + 1)), std::nullopt)
            << setting.key;
    }
}

TEST(RuleSettingsTest, ParseIntegerTakesMinusOneOnlyWhereTheRangeAllowsIt) {
    RuleSetting const& overtime = row("ctf_overtime_min");
    ASSERT_LE(overtime.min, -1);
    EXPECT_EQ(parseRuleSettingValue(overtime, "-1"), -1);
    RuleSetting const& score = row("score_limit");
    ASSERT_GT(score.min, -1);
    EXPECT_EQ(parseRuleSettingValue(score, "-1"), std::nullopt);
}

TEST(RuleSettingsTest, ParseIntegerRejectsAnythingButPlainDecimal) {
    RuleSetting const& score = row("score_limit");
    for (char const* text : {"+1", "1.0", " 1", "1 ", "", "-", "1a", "0x1"}) {
        EXPECT_EQ(parseRuleSettingValue(score, text), std::nullopt) << '"' << text << '"';
    }
}

TEST(RuleSettingsTest, ParseIntegerTakesNineDigitsButNotTen) {
    RuleSetting const& score = row("score_limit");
    ASSERT_LE(score.min, 1);
    ASSERT_GE(score.max, 1);
    EXPECT_EQ(parseRuleSettingValue(score, "000000001"), 1);
    EXPECT_EQ(parseRuleSettingValue(score, "0000000001"), std::nullopt);
}

TEST(RuleSettingsTest, ParseBoolTakesTheFourWordsInAnyCase) {
    RuleSetting const& ff = row("friendly_fire");
    ASSERT_EQ(ff.kind, RuleSettingKind::k_bool);
    for (char const* text : {"true", "TRUE", "True", "on", "ON", "oN"}) {
        EXPECT_EQ(parseRuleSettingValue(ff, text), 1) << text;
    }
    for (char const* text : {"false", "FALSE", "fAlSe", "off", "OFF", "Off"}) {
        EXPECT_EQ(parseRuleSettingValue(ff, text), 0) << text;
    }
}

TEST(RuleSettingsTest, ParseBoolRejectsDigitsYesAndEmpty) {
    RuleSetting const& ff = row("friendly_fire");
    for (char const* text : {"1", "0", "yes", "no", "", " true"}) {
        EXPECT_EQ(parseRuleSettingValue(ff, text), std::nullopt) << '"' << text << '"';
    }
}

TEST(RuleSettingsTest, TextWritesBoolsAsWords) {
    RuleSetting const& ff = row("friendly_fire");
    EXPECT_EQ(ruleSettingText(ff, 1), "true");
    EXPECT_EQ(ruleSettingText(ff, 0), "false");
}

TEST(RuleSettingsTest, TextWritesIntegersInDecimal) {
    RuleSetting const& overtime = row("ctf_overtime_min");
    EXPECT_EQ(ruleSettingText(overtime, -1), "-1");
    EXPECT_EQ(ruleSettingText(overtime, 0), "0");
    EXPECT_EQ(ruleSettingText(overtime, 42), "42");
}

TEST(RuleSettingsTest, TextOfEveryRangeEndParsesBack) {
    for (RuleSetting const& setting : k_rule_settings) {
        for (std::int64_t const value : {setting.min, setting.max}) {
            EXPECT_EQ(parseRuleSettingValue(setting, ruleSettingText(setting, value)), value)
                << setting.key;
        }
    }
}

TEST(RuleSettingsTest, TeamCountAppliesOnlyToModesWithTeams) {
    RuleSetting const& teams = row("team_count");
    ASSERT_GT(rulesFor(ModeKind::k_tdm).team_count, 0);
    ASSERT_EQ(rulesFor(ModeKind::k_ffa).team_count, 0);
    EXPECT_TRUE(ruleSettingApplies(teams, rulesFor(ModeKind::k_tdm)));
    EXPECT_FALSE(ruleSettingApplies(teams, rulesFor(ModeKind::k_ffa)));
}

TEST(RuleSettingsTest, CtfOvertimeAppliesOnlyToCtf) {
    RuleSetting const& overtime = row("ctf_overtime_min");
    EXPECT_TRUE(ruleSettingApplies(overtime, rulesFor(ModeKind::k_ctf)));
    EXPECT_FALSE(ruleSettingApplies(overtime, rulesFor(ModeKind::k_tdm)));
}

TEST(RuleSettingsTest, EveryOtherKeyAppliesToEveryMode) {
    for (RuleSetting const& setting : k_rule_settings) {
        if (setting.key == "team_count" || setting.key == "ctf_overtime_min") continue;
        for (ModeKind const kind : k_all_mode_kinds) {
            EXPECT_TRUE(ruleSettingApplies(setting, rulesFor(kind)))
                << setting.key << " " << modeName(kind);
        }
    }
}

// ctf has teams and is ctf, so every row applies there.
TEST(RuleSettingsTest, WithRuleSettingRoundTripsBothRangeEndsOfEveryRow) {
    ModeRules const base = rulesFor(ModeKind::k_ctf);
    for (RuleSetting const& setting : k_rule_settings) {
        ASSERT_TRUE(ruleSettingApplies(setting, base)) << setting.key;
        for (std::int64_t const value : {setting.min, setting.max}) {
            EXPECT_EQ(ruleSettingValue(withRuleSetting(base, setting, value), setting), value)
                << setting.key << " = " << value;
        }
    }
}

TEST(RuleSettingsTest, WithRuleSettingChangesNoOtherRowsValue) {
    ModeRules const base = rulesFor(ModeKind::k_ctf);
    for (RuleSetting const& setting : k_rule_settings) {
        ModeRules const changed = withRuleSetting(base, setting, setting.max);
        for (RuleSetting const& other : k_rule_settings) {
            if (other.key == setting.key) continue;
            EXPECT_EQ(ruleSettingValue(changed, other), ruleSettingValue(base, other))
                << setting.key << " moved " << other.key;
        }
    }
}

TEST(RuleSettingsTest, WithRuleSettingLeavesRulesUnchangedWhereItDoesNotApply) {
    ModeRules const ffa = rulesFor(ModeKind::k_ffa);
    RuleSetting const& teams = row("team_count");
    EXPECT_EQ(withRuleSetting(ffa, teams, teams.max), ffa);
    ModeRules const tdm = rulesFor(ModeKind::k_tdm);
    RuleSetting const& overtime = row("ctf_overtime_min");
    EXPECT_EQ(withRuleSetting(tdm, overtime, overtime.max), tdm);
}

TEST(RuleSettingsTest, EmptyOverlayLeavesRulesUnchanged) {
    ModeRules const tdm = rulesFor(ModeKind::k_tdm);
    EXPECT_EQ(withRuleOverlay(tdm, RuleOverlay{}), tdm);
}

TEST(RuleSettingsTest, OverlayIgnoresAKeyWithNoRow) {
    ModeRules const tdm = rulesFor(ModeKind::k_tdm);
    EXPECT_EQ(withRuleOverlay(tdm, RuleOverlay{{"no_such_setting", 1}}), tdm);
}

TEST(RuleSettingsTest, OverlayIgnoresTeamCountOnATeamlessMode) {
    ModeRules const ffa = rulesFor(ModeKind::k_ffa);
    RuleSetting const& teams = row("team_count");
    EXPECT_EQ(withRuleOverlay(ffa, RuleOverlay{{std::string(teams.key), teams.max}}), ffa);
}

TEST(RuleSettingsTest, OverlayAppliesTwoKeysAtOnceLikeTwoSingleSettings) {
    ModeRules const tdm = rulesFor(ModeKind::k_tdm);
    RuleSetting const& score = row("score_limit");
    RuleSetting const& warmup = row("warmup_s");
    ModeRules const got = withRuleOverlay(tdm, RuleOverlay{{std::string(score.key), score.max},
                                                           {std::string(warmup.key), warmup.max}});
    EXPECT_EQ(ruleSettingValue(got, score), score.max);
    EXPECT_EQ(ruleSettingValue(got, warmup), warmup.max);
    EXPECT_EQ(got, withRuleSetting(withRuleSetting(tdm, score, score.max), warmup, warmup.max));
}

TEST(RuleSettingsTest, EveryPresetValueNamesARowAndIsWithinItsRange) {
    for (ModePreset const& preset : k_mode_presets) {
        for (auto const& [key, value] : preset.values) {
            RuleSetting const* setting = findRuleSetting(key);
            ASSERT_NE(setting, nullptr) << preset.name << " " << key;
            EXPECT_EQ(parseRuleSettingValue(*setting, ruleSettingText(*setting, value)), value)
                << preset.name << " " << key;
        }
    }
}

TEST(RuleSettingsTest, WithModePresetSetsEachOfItsValues) {
    for (ModePreset const& preset : k_mode_presets) {
        ModeRules const got = withModePreset(rulesFor(preset.kind), preset);
        EXPECT_EQ(got.kind, preset.kind) << preset.name;
        for (auto const& [key, value] : preset.values) {
            EXPECT_EQ(ruleSettingValue(got, row(key)), value) << preset.name << " " << key;
        }
    }
}

TEST(RuleSettingsTest, WithModePresetDoesNotApplyThePresetKind) {
    ModePreset const& preset = k_mode_presets.front();
    ModeKind const other = preset.kind == ModeKind::k_ctf ? ModeKind::k_tdm : ModeKind::k_ctf;
    EXPECT_EQ(withModePreset(rulesFor(other), preset).kind, other);
}

}  // namespace
}  // namespace unbound
