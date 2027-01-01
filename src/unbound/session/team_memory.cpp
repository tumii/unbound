/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/team_memory.hpp"

#include <cstdint>

#include "src/unbound/net/messages.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/mode_change.hpp"
#include "unbound/game/player_role.hpp"

namespace unbound {

void noteTeamRequest(TeamMemory& memory, TeamRequestData const& sent, bool forfeit) {
    if (!forfeit) memory.held = sent;
}

// ISSUE 27-01-01-02 a late answer to an auto pick replaces a newer choice
void noteTeamAssigned(TeamMemory& memory, std::uint8_t team) {
    if (team == k_spectator_team) {
        memory.held = TeamRequestData{.kind = TeamRequestKind::k_spectate};
        return;
    }
    bool const keeps_role =
        memory.held &&
        (memory.held->kind == TeamRequestKind::k_auto_team ||
         (memory.held->kind == TeamRequestKind::k_join_team && memory.held->team_id == team));
    PlayerRole const role = keeps_role ? memory.held->role : PlayerRole::k_flex;
    memory.held =
        TeamRequestData{.kind = TeamRequestKind::k_join_team, .team_id = team, .role = role};
}

void noteTeamModeChange(TeamMemory& memory, ModeKind kind, LifeKind life, std::uint8_t team_count) {
    bool const kept = memory.held && memory.held->kind == TeamRequestKind::k_join_team &&
                      teamKeptAcrossModeChange(kind, life, team_count, memory.held->team_id);
    if (kept) {
        memory.held->role = PlayerRole::k_flex;
    } else {
        memory.held.reset();
    }
}

}  // namespace unbound
