/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/server/round_end_respawn.hpp"

#include <algorithm>

#include "src/unbound/physics/world_state.hpp"
#include "unbound/game/match_event.hpp"

namespace unbound {

std::vector<std::uint64_t> roundEndRespawnIds(GameServer const& server) {
    std::vector<std::uint64_t> ids;
    if (!server.sliceWarsFront()) return ids;
    if (std::ranges::none_of(server.matchEvents(), [](MatchEventData const& event) {
            return event.kind == MatchEventKind::k_round_end;
        })) {
        return ids;
    }
    for (std::uint64_t const id : server.queue()) {
        if (!server.isDuelist(id)) continue;
        if (std::ranges::any_of(server.state().agents, [&](PlayerState const& agent) {
                return agent.spawn.agent_id == id;
            })) {
            continue;
        }
        ids.push_back(id);
    }
    return ids;
}

}  // namespace unbound
