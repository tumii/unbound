/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/rules/spot_report.hpp"

#include <cstdint>
#include <string>
#include <string_view>

#include "src/unbound/rules/speed_class.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/game/player_role.hpp"

namespace unbound {

namespace {

/// \brief Appends " " and `word` to `line` when `word` is non-empty.
void appendWord(std::string& line, std::string_view word) {
    if (word.empty()) return;
    line += ' ';
    line += word;
}

}  // namespace

std::string_view spotSpeedWord(SpeedClass speed) {
    switch (speed) {
        case SpeedClass::k_still:
            return "";
        case SpeedClass::k_slow:
            return "slow";
        case SpeedClass::k_fast:
            return "fast";
        case SpeedClass::k_very_fast:
            return "very fast";
        case SpeedClass::k_ludicrous:
            return "ludicrously fast";
    }
    return "";
}

std::string_view spotDamageWord(std::int32_t armor, std::int32_t max_armor) {
    std::int64_t const scaled = std::int64_t{armor} * 100;
    std::int64_t const max = max_armor;
    if (scaled > 90 * max) return "full";
    if (scaled < 10 * max) return "very low";
    if (scaled < 33 * max) return "low";
    return "";
}

std::string spotLineText(SpotFacts const& facts) {
    auto const& description = suit::describe(facts.suit);
    std::string line = "Spotted";
    appendWord(line, spotSpeedWord(speedClassOf(facts.speed_mm_s)));
    appendWord(line, spotDamageWord(facts.armor, description.armor));
    appendWord(line, description.display_name);
    if (facts.role.has_value()) appendWord(line, playerRoleName(*facts.role));
    appendWord(line, facts.where);
    return line;
}

}  // namespace unbound
