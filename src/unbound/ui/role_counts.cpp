/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/ui/role_counts.hpp"

#include <algorithm>

namespace unbound::ui {

RoleCount roleCountFor(std::span<PlayerScore const> stats, std::uint8_t team, PlayerRole role,
                       std::optional<std::uint64_t> local_agent_id, std::size_t team_size) {
    auto const counts = [&](PlayerScore const& row) {
        return row.present && row.team_id == team && row.role == role &&
               !(local_agent_id.has_value() && row.agent_id == *local_agent_id);
    };
    return RoleCount{static_cast<std::size_t>(std::ranges::count_if(stats, counts)), team_size};
}

RoleCountTone roleCountTone(RoleCount const& count) {
    if (count.in_role == 0) return RoleCountTone::k_empty;
    if (2 * count.in_role > count.team_size) return RoleCountTone::k_crowded;
    return RoleCountTone::k_normal;
}

std::string roleCountText(RoleCount const& count) {
    return "(" + std::to_string(count.in_role) + "/" + std::to_string(count.team_size) + ")";
}

}  // namespace unbound::ui
