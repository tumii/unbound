/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "unbound/game/game_mode.hpp"

namespace unbound {

/// \brief How a rule setting's value is written in a command.
enum class RuleSettingKind : std::uint8_t {
    k_integer,  ///< decimal, optional leading '-', at most 9 digits
    k_bool,     ///< true | false | on | off (ASCII case-insensitive); held as 1 / 0
};

/// \brief One match rule a running server may change: its server-config key, value kind and
///   accepted range (rule semantics: the value is what ModeRules holds).
struct RuleSetting {
    std::string_view key;
    RuleSettingKind kind = RuleSettingKind::k_integer;
    std::int64_t min = 0;
    std::int64_t max = 0;  ///< k_bool: min 0, max 1
};

/// \brief Every rule setting, in the order /list settings shows them.
inline constexpr std::array<RuleSetting, 16> k_rule_settings{{
    {"score_limit", RuleSettingKind::k_integer, 0, 1'000'000},
    {"match_limit", RuleSettingKind::k_integer, 0, 100},
    {"map_time_limit_s", RuleSettingKind::k_integer, 0, 86'400},
    {"time_limit_s", RuleSettingKind::k_integer, 0, 86'400},
    {"friendly_fire", RuleSettingKind::k_bool, 0, 1},
    {"warmup_s", RuleSettingKind::k_integer, 0, 3'600},
    {"intermission_s", RuleSettingKind::k_integer, 0, 3'600},
    {"team_count", RuleSettingKind::k_integer, 1, k_max_teams},
    {"suit_cap_light", RuleSettingKind::k_integer, 0, 3},
    {"suit_cap_medium", RuleSettingKind::k_integer, 0, 3},
    {"suit_cap_heavy", RuleSettingKind::k_integer, 0, 3},
    {"flag_return_s", RuleSettingKind::k_integer, 1, 3'600},
    {"ctf_overtime_min", RuleSettingKind::k_integer, -1, 600},
    {"flag_kill_holder", RuleSettingKind::k_integer, 0, 1'000},
    {"flag_kill_others", RuleSettingKind::k_integer, 0, 1'000},
    {"flag_hold_score", RuleSettingKind::k_integer, 0, 1'000},
}};

/// \brief The row of k_rule_settings whose key equals `key` byte for byte, or nullptr.
/// \detail Case and prefixes do not match: "Score_Limit", "score" and "" give nullptr.
[[nodiscard]] RuleSetting const* findRuleSetting(std::string_view key);

/// \brief `text` as a value of `setting`, or nullopt.
/// \detail k_integer: an optional '-' then 1 to 9 decimal digits, nothing else ("+1", "1.0",
///   " 1", "" are not integers), and the value within [min, max]. k_bool: "true" or "on" -> 1,
///   "false" or "off" -> 0, ASCII case-insensitive; anything else (including "1", "yes", "")
///   nullopt. Pure.
[[nodiscard]] std::optional<std::int64_t> parseRuleSettingValue(RuleSetting const& setting,
                                                                std::string_view text);

/// \brief How `value` is written: k_bool "true" (non-zero) or "false"; k_integer decimal with a
///   leading '-' when negative. Pure.
[[nodiscard]] std::string ruleSettingText(RuleSetting const& setting, std::int64_t value);

/// \brief Whether `setting` changes `rules` at all: team_count only when rules.team_count > 0;
///   ctf_overtime_min only when rules.kind == ModeKind::k_ctf; every other key always. Pure.
[[nodiscard]] bool ruleSettingApplies(RuleSetting const& setting, ModeRules const& rules);

/// \brief The value `rules` holds for `setting` (friendly_fire 1 or 0; suit caps the thirds at
///   that suit's index; ctf_overtime_min is overtime_min). Pure.
/// \pre `setting` is a row of k_rule_settings (matched by key).
[[nodiscard]] std::int64_t ruleSettingValue(ModeRules const& rules, RuleSetting const& setting);

/// \brief `rules` with `setting` set to `value` where ruleSettingApplies, else `rules` unchanged.
/// \detail Afterwards ruleSettingValue(result, setting) == value whenever it applied. Pure.
/// \pre `setting` is a row of k_rule_settings (matched by key); parseRuleSettingValue would
///   accept `value` (min <= value <= max).
[[nodiscard]] ModeRules withRuleSetting(ModeRules rules, RuleSetting const& setting,
                                        std::int64_t value);

/// \brief Rule settings set by command: key -> value.
using RuleOverlay = std::map<std::string, std::int64_t, std::less<>>;

/// \brief `rules` with every overlay entry applied by withRuleSetting, in k_rule_settings order
///   (team_count's applicability judged on the rules as they stand when it is reached); a key
///   with no row is ignored. Pure.
/// \pre every value is within its row's range.
[[nodiscard]] ModeRules withRuleOverlay(ModeRules rules, RuleOverlay const& overlay);

/// \brief A named mode preset: a mode plus rule values (the shipped server presets).
struct ModePreset {
    std::string_view name;
    ModeKind kind = ModeKind::k_roam;
    std::array<std::pair<std::string_view, std::int64_t>, 4> values{};
};

/// \brief The presets, in /list modes order after the plain modes.
inline constexpr std::array<ModePreset, 2> k_mode_presets{{
    {"rabbit",
     ModeKind::k_ffa,
     {{{"score_limit", 300},
       {"flag_kill_holder", 10},
       {"flag_kill_others", 0},
       {"flag_hold_score", 1}}}},
    {"ftdm",
     ModeKind::k_tdm,
     {{{"score_limit", 50},
       {"flag_kill_holder", 2},
       {"flag_kill_others", 1},
       {"flag_hold_score", 0}}}},
}};

/// \brief The preset of k_mode_presets named `name` byte for byte, or nullptr.
[[nodiscard]] ModePreset const* findModePreset(std::string_view name);

/// \brief `rules` with each of `preset`'s values applied by withRuleSetting, in its order.
/// \detail `preset.kind` is not applied: the caller starts from rulesFor(preset.kind). A value
///   whose key has no row is skipped. Pure.
[[nodiscard]] ModeRules withModePreset(ModeRules rules, ModePreset const& preset);

}  // namespace unbound
