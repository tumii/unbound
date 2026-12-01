/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/joiner_link.hpp"

namespace unbound {

std::optional<WelcomeAdoption> adoptWelcome(JoinerLink& link, WelcomeFacts const& welcome) {
    bool const new_generation = welcome.map_generation != link.map_generation;
    if (!link.connection_lost && !link.awaiting_map_welcome && !new_generation &&
        welcome.world_tick_ns <= link.last_welcome_ns) {
        return std::nullopt;
    }
    WelcomeAdoption const adoption{
        .was_reconnect = link.connection_lost,
        .was_map_change = link.awaiting_map_welcome || new_generation,
        .first_real_id =
            link.local_id == k_unspawned_agent_id && welcome.agent_id != k_unspawned_agent_id,
    };
    link = JoinerLink{
        .map_generation = welcome.map_generation,
        .last_welcome_ns = welcome.world_tick_ns,
        .local_id = welcome.agent_id,
        .connection_lost = false,
        .awaiting_map_welcome = false,
        .map_wait_hello_sent = false,
    };
    return adoption;
}

bool acceptsGameEvents(JoinerLink const& link, std::uint32_t map_generation) {
    return map_generation == link.map_generation;
}

}  // namespace unbound
