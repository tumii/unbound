/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "unbound/game/game_mode.hpp"

// Pure text and lookups for the shootout line display: a player's place in its team's announced
// line (scoreboard LINE column) and one team's next-round row in the match strip.
namespace unbound::ui {

/// \brief How many names a strip row lists before it summarises the rest as " +n".
inline constexpr std::size_t k_shootout_strip_names = 3;

/// \brief The 1-based place of `agent_id` in `lines[team]` (front = 1); 0 when `team` is above
///   k_max_teams or `agent_id` is not in that line. Pure.
/// \detail Total: an empty line, team 0 with an empty index 0 and an out-of-range `team` all
///   give 0 without reading outside `lines`. Agent id 0 is an ordinary id.
[[nodiscard]] std::int64_t shootoutLinePosition(
    std::array<std::vector<std::uint64_t>, k_max_teams + 1> const& lines, std::uint8_t team,
    std::uint64_t agent_id);

/// \brief One strip row: `team_name` + ": " + the first k_shootout_strip_names entries of
///   `names` joined with " > ", then " +<n>" when n more names follow. `team_name` + ": -" for
///   an empty `names`. Pure.
/// \detail E.g. ("CORE", {"Ann", "Bob"}) -> "CORE: Ann > Bob";
///   ("DEEP", {"a", "b", "c", "d", "e"}) -> "DEEP: a > b > c +2". Names are kept as given,
///   spaces included.
[[nodiscard]] std::string shootoutLineText(std::string_view team_name,
                                           std::span<std::string const> names);

}  // namespace unbound::ui
