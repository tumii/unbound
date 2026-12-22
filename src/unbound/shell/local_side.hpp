/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>

#include "src/unbound/shell/session_datums.hpp"
#include "unbound/kinematics/knowledge.hpp"

// The one rule for which side the local player belongs to: what it may see outside a playback.
namespace unbound::shell {

/// \brief The side whose knowledge limits what the local player sees, or nullopt when nothing does.
/// \detail nullopt during any playback (`view.replay_playback.active`). Otherwise
///   `knowledgeSideFor(has_side_body, local_agent_id, view.local.server_team)` with `has_side_body`
///   = `view.local.has_body`, or true when `view.team_count == 0` and `view.local.agent_id` is set:
///   a teamless player keeps its side while it is dead. A spectator (`k_spectator_team`) has none.
///   Pure.
[[nodiscard]] inline std::optional<KnowledgeSide> localSide(SessionView const& view,
                                                            std::uint64_t local_agent_id) {
    if (view.replay_playback.active) return std::nullopt;
    bool const has_side_body =
        view.local.has_body || (view.team_count == 0 && view.local.agent_id.has_value());
    return knowledgeSideFor(has_side_body, local_agent_id, view.local.server_team);
}

}  // namespace unbound::shell
