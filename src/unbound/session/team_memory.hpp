/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>

#include "src/unbound/net/messages.hpp"
#include "unbound/game/game_mode.hpp"

// A joined client's memory of its last team, role or spectate choice. The client thread
// (session/client_session.hpp, "Rejoin") repeats it to a host that has no agent for this client.

namespace unbound {

/// \brief The team choice a joined client repeats to a host that no longer knows it.
struct TeamMemory {
    /// The request to send again; empty: nothing was chosen, or a mode change dropped it.
    std::optional<TeamRequestData> held;
};

/// \brief Notes a team request the client sends: `held` becomes `sent`.
/// \detail With `forfeit` (a duelist's spectate request, which the host answers as a forfeit and
///   which does not make the player a spectator by choice) nothing changes. Pure on `memory`.
void noteTeamRequest(TeamMemory& memory, TeamRequestData const& sent, bool forfeit);

/// \brief Notes the team a k_team_assigned names.
/// \detail `k_spectator_team`: `held` becomes a k_spectate request (team 0, role k_flex). Any other
///   team, 0 included: `held` becomes a k_join_team request for it, also when nothing was held. Its
///   role is the held one when `held` was a k_auto_team request or a k_join_team request for the
///   same team, else k_flex. Pure on `memory`.
void noteTeamAssigned(TeamMemory& memory, std::uint8_t team);

/// \brief Notes a mode change to a mode of kind `kind`, life `life` and `team_count` teams.
/// \detail A held k_join_team request whose team `teamKeptAcrossModeChange(kind, life, team_count,
///   team)` keeps stays with role k_flex; every other `held` is dropped, a held spectate or auto
///   request included. The same rule as GameHost::resetTeamsForNewMode and the join funnel. Pure
///   on `memory`.
void noteTeamModeChange(TeamMemory& memory, ModeKind kind, LifeKind life, std::uint8_t team_count);

}  // namespace unbound
