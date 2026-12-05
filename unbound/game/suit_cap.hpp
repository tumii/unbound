/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>

namespace unbound {

/// \brief A cap of 3 thirds: the whole team may field the suit.
inline constexpr std::uint8_t k_suit_cap_unlimited = 3;

/// \brief How many players of a team of `team_size` may field a suit capped at `thirds`:
///   ceil(team_size * thirds / 3), i.e. (team_size * thirds + 2) / 3.
/// \pre thirds <= 3.
/// \detail thirds 0 -> 0; thirds 3 -> team_size; team_size 0 -> 0. Pure, constexpr.
[[nodiscard]] constexpr std::size_t suitCap(std::uint8_t thirds, std::size_t team_size) {
    return (team_size * thirds + 2) / 3;
}

/// \brief Whether one more player may take the suit: `others_in_suit < suitCap(thirds,
///   team_size)`.
/// \pre thirds <= 3; team_size counts the asking player.
[[nodiscard]] constexpr bool suitCapAllows(std::uint8_t thirds, std::size_t team_size,
                                           std::size_t others_in_suit) {
    return others_in_suit < suitCap(thirds, team_size);
}

}  // namespace unbound
