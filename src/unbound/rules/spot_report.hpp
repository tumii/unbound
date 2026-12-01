/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "src/unbound/rules/speed_class.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/game/player_role.hpp"

namespace unbound {

/// \brief What a spot line says about its target.
struct SpotFacts {
    std::int64_t speed_mm_s = 0;  ///< llround of the 3D velocity's length, mm/s
    std::int32_t armor = 0;       ///< current armor hitpoints
    suit::SuitType suit = suit::SuitType::k_light;
    std::optional<PlayerRole> role;  ///< set in a mode with roles only
    std::string_view where;          ///< the callout name (world/callout_area.hpp)
};

/// \brief The speed word: "" for k_still, "slow", "fast", "very fast", "ludicrously fast". Pure.
[[nodiscard]] std::string_view spotSpeedWord(SpeedClass speed);

/// \brief The damage word of `armor` out of `max_armor`: "full" when armor * 100 > 90 *
///   max_armor; else "very low" when armor * 100 < 10 * max_armor; else "low" when armor * 100 <
///   33 * max_armor; else "". So exactly 90% and exactly 33% say nothing, exactly 10% says "low".
///   Armor above the maximum says "full". Pure.
/// \pre max_armor > 0.
[[nodiscard]] std::string_view spotDamageWord(std::int32_t armor, std::int32_t max_armor);

/// \brief The spot line: "Spotted", then, each preceded by one space and only when non-empty:
///   spotSpeedWord(speedClassOf(facts.speed_mm_s)), spotDamageWord(facts.armor,
///   suit::describe(facts.suit).armor), suit::describe(facts.suit).display_name,
///   playerRoleName(*facts.role) when facts.role is set, facts.where. E.g. a heavy below 20 km/h
///   at 30% armor, role k_on_flag, in "North": "Spotted low Heavy On Flag North"; a light at
///   250 km/h at 95% armor, role k_capper, in "South West": "Spotted very fast full Light Capper
///   South West"; a medium at 150 km/h at 50% armor without a role in "Center": "Spotted fast
///   Medium Center". Pure.
/// \pre facts.suit < SuitType::k_count; facts.speed_mm_s >= 0.
[[nodiscard]] std::string spotLineText(SpotFacts const& facts);

}  // namespace unbound
