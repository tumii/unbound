/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "unbound/common/suit/suit_type.hpp"

namespace unbound {

/// \brief One bot the session thread keeps alive across world rebuilds: its agent id, the team
///   it was requested on (config `bot_team`, `/bot spawn`, `/team`) and its suit.
/// \detail `team` is never overwritten by a mode change: every rebuild places the body on
///   `resolveBotTeam(team, team_count)` of the running mode (session/session_world.hpp), so a bot
///   asked for on team 2 is teamless in roam and back on team 2 after the next `/mode tdm`.
struct BotEntry {
    std::uint64_t agent_id = 0;
    std::uint8_t team = 0;
    suit::SuitType suit = suit::SuitType::k_light;
};

/// \brief Most bots a session's roster may hold (the `bots` config field's upper bound).
inline constexpr std::size_t k_max_bots = 32;

/// \brief Most bots one `/bot spawn` may add (a guard against a typo flooding the world).
inline constexpr int k_max_bot_spawn_per_command = 16;

/// \brief The suit of the `index`-th bot of an unsuited spawn: light, medium, heavy, repeating
///   (index 0 is light).
[[nodiscard]] constexpr suit::SuitType rotatedBotSuit(std::size_t index) {
    switch (index % 3) {
        case 0:
            return suit::SuitType::k_light;
        case 1:
            return suit::SuitType::k_medium;
        default:
            return suit::SuitType::k_heavy;
    }
}

/// \brief `count` entries with ids `first_id, first_id + 1, ...`, all on `team`, suits
///   `rotatedBotSuit(0..count-1)`. Empty for `count <= 0`.
[[nodiscard]] std::vector<BotEntry> seedBotRoster(int count, std::uint8_t team,
                                                  std::uint64_t first_id);

}  // namespace unbound
