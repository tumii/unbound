/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>

#include "src/unbound/render/session_types.hpp"
#include "unbound/game/player_role.hpp"

// How many teammates hold each role, against the team's size, and how that count is drawn on the
// role step's buttons. Pure rules, no drawing, so the behaviour is unit-tested without a window.
namespace unbound::ui {

/// \brief How many of a team hold one role, against the team's size.
struct RoleCount {
    std::size_t in_role = 0;    ///< teammates (not the local player) holding the role
    std::size_t team_size = 0;  ///< the team's size, the local player included
};

/// \brief How a role's count is drawn.
enum class RoleCountTone : std::uint8_t {
    k_normal,   ///< the text colour
    k_empty,    ///< nobody holds the role: red and bold
    k_crowded,  ///< more than half the team holds it: yellow
};

/// \brief The count for `role` on `team`: in_role = the number of rows in `stats` with `present`,
///   `team_id == team`, `role == role` and `agent_id` not equal to `*local_agent_id` (no row is
///   skipped when `local_agent_id` is empty); team_size = `team_size`, copied. Pure.
/// \detail Rows of other teams, absent rows (`present == false`) and the local player's own row
///   never count. Bots count only under k_flex, the role their rows carry. An empty `stats` gives
///   in_role 0.
[[nodiscard]] RoleCount roleCountFor(std::span<PlayerScore const> stats, std::uint8_t team,
                                     PlayerRole role, std::optional<std::uint64_t> local_agent_id,
                                     std::size_t team_size);

/// \brief k_empty when in_role == 0; else k_crowded when 2 * in_role > team_size; else
///   k_normal. Pure.
/// \detail Exactly half is k_normal (2 of 4); one over half is k_crowded (3 of 5). With
///   team_size 0 every non-zero count is k_crowded.
[[nodiscard]] RoleCountTone roleCountTone(RoleCount const& count);

/// \brief "(<in_role>/<team_size>)", decimal, no spaces, e.g. "(1/5)". Pure.
[[nodiscard]] std::string roleCountText(RoleCount const& count);

}  // namespace unbound::ui
