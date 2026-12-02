/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>

#include "src/unbound/net/messages.hpp"

// A joining client's link to its host: which world it holds, and the rules by which a Welcome
// replaces it and a game-event batch belongs to it. Shared by the session's joining client and
// the stress client.

namespace unbound {

/// \brief What a joining client knows about the world it holds and why the next Welcome may
///   replace it. The thread sets connection_lost, awaiting_map_welcome and map_wait_hello_sent;
///   adoptWelcome clears them and sets the rest.
struct JoinerLink {
    std::uint32_t map_generation = 0;               ///< the generation of the last adopted Welcome
    std::int64_t last_welcome_ns = -1;              ///< its world tick (ns); -1 before the first
    std::uint64_t local_id = k_unspawned_agent_id;  ///< the agent id the client plays
    bool connection_lost = false;                   ///< a declared outage: the host went silent
    bool awaiting_map_welcome = false;  ///< an announced map change dropped the held world
    bool map_wait_hello_sent = false;   ///< a re-Hello went out while awaiting that Welcome
};

/// \brief The three facts of a k_welcome that decide its adoption.
struct WelcomeFacts {
    std::uint64_t agent_id = k_unspawned_agent_id;  ///< decodeWelcomeAgentId
    std::uint32_t map_generation = 0;               ///< decodeWelcomeMapGeneration
    std::int64_t world_tick_ns = 0;                 ///< toNanos(decodeWelcomeWorld(...).tick)
};

/// \brief How an adopted Welcome replaces the held world.
struct WelcomeAdoption {
    bool was_reconnect = false;   ///< adopted while connection_lost
    bool was_map_change = false;  ///< adopted while awaiting_map_welcome, or of a new generation
    bool first_real_id = false;   ///< local_id went from k_unspawned_agent_id to a real id
    /// \brief Whether the client keeps what it knows of the world it held (merges the Welcome
    ///   with its last snapshot, keeps cached loadouts and mine edges): neither a reconnect nor a
    ///   map change.
    [[nodiscard]] bool keepsWorld() const { return !was_reconnect && !was_map_change; }
};

/// \brief Decides whether `welcome` replaces the world `link` holds, and updates `link` when it
///   does.
/// \detail A Welcome is stale, and nullopt is returned with `link` unchanged, exactly when all
///   of these hold:
///   - `!link.connection_lost`;
///   - `!link.awaiting_map_welcome`;
///   - `welcome.map_generation == link.map_generation`;
///   - `welcome.world_tick_ns <= link.last_welcome_ns`.
///   That is a UDP duplicate or reorder of an already adopted world.
///   Otherwise it is adopted:
///   - the result has `was_reconnect = link.connection_lost`;
///   - `was_map_change = link.awaiting_map_welcome || welcome.map_generation !=
///     link.map_generation`;
///   - `first_real_id = link.local_id == k_unspawned_agent_id && welcome.agent_id !=
///     k_unspawned_agent_id`;
///   - `link` becomes {welcome.map_generation, welcome.world_tick_ns, welcome.agent_id, false,
///     false, false}.
///   A declared outage or a pending map Welcome accepts any tick, since a restarted host's or a
///   new map's clock starts near zero. So does a new generation. An unspawned-id Welcome is
///   decided by the same rule. On a fresh link (`JoinerLink{}`, `last_welcome_ns` -1) a Welcome
///   of generation 0 is stale only when its tick is at most -1. Pure.
[[nodiscard]] std::optional<WelcomeAdoption> adoptWelcome(JoinerLink& link,
                                                          WelcomeFacts const& welcome);

/// \brief Whether a k_game_events batch stamped `map_generation` belongs to the world `link`
///   holds: `map_generation == link.map_generation`. A batch of another generation is one the
///   host's reliable stream still resends from a map it has changed away from. Pure.
[[nodiscard]] bool acceptsGameEvents(JoinerLink const& link, std::uint32_t map_generation);

}  // namespace unbound
