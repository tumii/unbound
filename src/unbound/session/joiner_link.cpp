/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/joiner_link.hpp"

#include "unbound/kinematics/tuning.hpp"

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

ReliableStreamConfig joinedClientReliableConfig() {
    return ReliableStreamConfig{
        .initial_rto_ticks = k_joined_client_initial_rto_ticks,
        .min_rto_ticks = k_joined_client_min_rto_ticks,
        .max_rto_ticks = k_joined_client_max_rto_ticks,
        .early_resend_offsets = {k_joined_client_early_resend_offsets.begin(),
                                 k_joined_client_early_resend_offsets.end()},
        .max_resends_per_drain = k_joined_client_max_resends_per_drain,
        .ride_along_expired = true,
    };
}

std::int64_t pingRttTicks(std::int64_t sample_ns) {
    return (sample_ns + k_physics_tick_ns - 1) / k_physics_tick_ns;
}

bool awaitsReliableRestart(JoinerLink const& link) {
    return link.connection_lost || link.map_wait_hello_sent;
}

bool acceptsUnauthenticatedControl(JoinerLink const& link) { return awaitsReliableRestart(link); }

}  // namespace unbound
