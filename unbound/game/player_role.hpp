/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

#include "unbound/game/game_mode.hpp"

namespace unbound {
inline namespace game {

/// \brief A player's role in a mode with roles (modeHasRoles): chosen in the spawn funnel, used
///   by scoring, the scoreboard and spot lines. k_flex is the default (the AUTO/FLEX choice).
/// \detail The enumerator value is the wire byte; values >= k_player_role_count are invalid.
enum class PlayerRole : std::uint8_t { k_flex, k_capper, k_offense, k_defense, k_on_flag };

/// \brief Number of PlayerRole values (decoders reject bytes at or past it).
inline constexpr std::size_t k_player_role_count = 5;

/// \brief One role's strings; k_player_role_texts holds one per PlayerRole.
struct PlayerRoleText {
    std::string_view name;
    std::string_view label;
    std::string_view abbreviation;
};

/// \brief The strings of every role, one row per PlayerRole in enumerator order.
inline constexpr std::array<PlayerRoleText, k_player_role_count> k_player_role_texts{{
    {"Flex", "AUTO/FLEX", "FLX"},
    {"Capper", "CAPPER", "CAP"},
    {"Offense", "OFFENSE", "OFF"},
    {"Defense", "DEFENSE", "DEF"},
    {"On Flag", "ON FLAG", "FLG"},
}};

/// \brief The role's name in prose: "Flex", "Capper", "Offense", "Defense", "On Flag".
/// \pre role < k_player_role_count.
[[nodiscard]] constexpr std::string_view playerRoleName(PlayerRole role) {
    return k_player_role_texts[static_cast<std::size_t>(role)].name;
}

/// \brief The role's label on a picker button: "AUTO/FLEX", "CAPPER", "OFFENSE", "DEFENSE",
///   "ON FLAG".
/// \pre role < k_player_role_count.
[[nodiscard]] constexpr std::string_view playerRoleLabel(PlayerRole role) {
    return k_player_role_texts[static_cast<std::size_t>(role)].label;
}

/// \brief The role's three-letter cell text: "FLX", "CAP", "OFF", "DEF", "FLG".
/// \pre role < k_player_role_count.
[[nodiscard]] constexpr std::string_view playerRoleAbbreviation(PlayerRole role) {
    return k_player_role_texts[static_cast<std::size_t>(role)].abbreviation;
}

/// \brief Whether players pick a role in `mode`: true for ModeKind::k_ctf only. Pure.
[[nodiscard]] constexpr bool modeHasRoles(ModeKind mode) { return mode == ModeKind::k_ctf; }

}  // namespace game
}  // namespace unbound
