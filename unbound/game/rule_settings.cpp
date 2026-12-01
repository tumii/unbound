/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/game/rule_settings.hpp"

#include <algorithm>
#include <cstddef>

namespace unbound {

namespace {

constexpr std::size_t k_max_integer_digits = 9;
constexpr auto k_light_index = static_cast<std::size_t>(suit::SuitType::k_light);
constexpr auto k_medium_index = static_cast<std::size_t>(suit::SuitType::k_medium);
constexpr auto k_heavy_index = static_cast<std::size_t>(suit::SuitType::k_heavy);

[[nodiscard]] bool equalsIgnoreCase(std::string_view text, std::string_view lower) {
    return std::ranges::equal(text, lower, [](char a, char b) {
        char const folded = (a >= 'A' && a <= 'Z') ? static_cast<char>(a - 'A' + 'a') : a;
        return folded == b;
    });
}

}  // namespace

RuleSetting const* findRuleSetting(std::string_view key) {
    auto const it = std::ranges::find(k_rule_settings, key, &RuleSetting::key);
    return it == k_rule_settings.end() ? nullptr : &*it;
}

std::optional<std::int64_t> parseRuleSettingValue(RuleSetting const& setting,
                                                  std::string_view text) {
    if (setting.kind == RuleSettingKind::k_bool) {
        if (equalsIgnoreCase(text, "true") || equalsIgnoreCase(text, "on")) {
            return 1;
        }
        if (equalsIgnoreCase(text, "false") || equalsIgnoreCase(text, "off")) {
            return 0;
        }
        return std::nullopt;
    }
    bool const negative = !text.empty() && text.front() == '-';
    std::string_view const digits = negative ? text.substr(1) : text;
    if (digits.empty() || digits.size() > k_max_integer_digits) {
        return std::nullopt;
    }
    std::int64_t magnitude = 0;
    for (char const c : digits) {
        if (c < '0' || c > '9') {
            return std::nullopt;
        }
        magnitude = magnitude * 10 + (c - '0');
    }
    std::int64_t const value = negative ? -magnitude : magnitude;
    if (value < setting.min || value > setting.max) {
        return std::nullopt;
    }
    return value;
}

std::string ruleSettingText(RuleSetting const& setting, std::int64_t value) {
    if (setting.kind == RuleSettingKind::k_bool) {
        return value != 0 ? "true" : "false";
    }
    return std::to_string(value);
}

bool ruleSettingApplies(RuleSetting const& setting, ModeRules const& rules) {
    if (setting.key == "team_count") {
        return rules.team_count > 0;
    }
    if (setting.key == "ctf_overtime_min") {
        return rules.kind == ModeKind::k_ctf;
    }
    return true;
}

std::int64_t ruleSettingValue(ModeRules const& rules, RuleSetting const& setting) {
    auto const key = setting.key;
    if (key == "score_limit") {
        return rules.score_limit;
    }
    if (key == "match_limit") {
        return rules.match_limit;
    }
    if (key == "map_time_limit_s") {
        return rules.map_time_limit_s;
    }
    if (key == "time_limit_s") {
        return rules.time_limit_s;
    }
    if (key == "friendly_fire") {
        return rules.friendly_fire ? 1 : 0;
    }
    if (key == "warmup_s") {
        return rules.warmup_s;
    }
    if (key == "intermission_s") {
        return rules.intermission_s;
    }
    if (key == "team_count") {
        return rules.team_count;
    }
    if (key == "suit_cap_light") {
        return rules.suit_cap_thirds[k_light_index];
    }
    if (key == "suit_cap_medium") {
        return rules.suit_cap_thirds[k_medium_index];
    }
    if (key == "suit_cap_heavy") {
        return rules.suit_cap_thirds[k_heavy_index];
    }
    if (key == "flag_return_s") {
        return rules.flag_return_s;
    }
    if (key == "ctf_overtime_min") {
        return rules.overtime_min;
    }
    if (key == "flag_kill_holder") {
        return rules.flag_kill_holder;
    }
    if (key == "flag_kill_others") {
        return rules.flag_kill_others;
    }
    return rules.flag_hold_score;
}

ModeRules withRuleSetting(ModeRules rules, RuleSetting const& setting, std::int64_t value) {
    if (!ruleSettingApplies(setting, rules)) {
        return rules;
    }
    auto const key = setting.key;
    auto const wide = static_cast<std::uint32_t>(value);
    auto const narrow = static_cast<std::uint8_t>(value);
    if (key == "score_limit") {
        rules.score_limit = wide;
    } else if (key == "match_limit") {
        rules.match_limit = wide;
    } else if (key == "map_time_limit_s") {
        rules.map_time_limit_s = wide;
    } else if (key == "time_limit_s") {
        rules.time_limit_s = wide;
    } else if (key == "friendly_fire") {
        rules.friendly_fire = value != 0;
    } else if (key == "warmup_s") {
        rules.warmup_s = wide;
    } else if (key == "intermission_s") {
        rules.intermission_s = wide;
    } else if (key == "team_count") {
        rules.team_count = narrow;
    } else if (key == "suit_cap_light") {
        rules.suit_cap_thirds[k_light_index] = narrow;
    } else if (key == "suit_cap_medium") {
        rules.suit_cap_thirds[k_medium_index] = narrow;
    } else if (key == "suit_cap_heavy") {
        rules.suit_cap_thirds[k_heavy_index] = narrow;
    } else if (key == "flag_return_s") {
        rules.flag_return_s = wide;
    } else if (key == "ctf_overtime_min") {
        rules.overtime_min = static_cast<std::int32_t>(value);
    } else if (key == "flag_kill_holder") {
        rules.flag_kill_holder = wide;
    } else if (key == "flag_kill_others") {
        rules.flag_kill_others = wide;
    } else if (key == "flag_hold_score") {
        rules.flag_hold_score = wide;
    }
    return rules;
}

ModeRules withRuleOverlay(ModeRules rules, RuleOverlay const& overlay) {
    for (RuleSetting const& setting : k_rule_settings) {
        if (auto const it = overlay.find(setting.key); it != overlay.end()) {
            rules = withRuleSetting(rules, setting, it->second);
        }
    }
    return rules;
}

ModePreset const* findModePreset(std::string_view name) {
    auto const it = std::ranges::find(k_mode_presets, name, &ModePreset::name);
    return it == k_mode_presets.end() ? nullptr : &*it;
}

ModeRules withModePreset(ModeRules rules, ModePreset const& preset) {
    for (auto const& [key, value] : preset.values) {
        if (RuleSetting const* setting = findRuleSetting(key); setting != nullptr) {
            rules = withRuleSetting(rules, *setting, value);
        }
    }
    return rules;
}

}  // namespace unbound
