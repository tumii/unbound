/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <string>

#include "unbound/common/color.hpp"

// Who an agent is to the players, as pure data.
namespace unbound {

/// \brief Who an agent is to the players: its display name, body and effect colours and an
///   advisory uid. Sent on join and on change (k_player_info, k_roster), never per snapshot.
/// \detail `agent_id` names the agent in the world (`AgentSpawn::agent_id`); a k_player_info
///   payload does not carry it (the server knows the sender), so a decoded one has 0.
///   `body_color` and `effect_color` (the skiing glow and jet trail tint) travel as r, g, b; the
///   wire never carries alpha, which a decoded identity has at 255. `name` is capped at
///   `k_max_player_name_bytes` (net/messages.hpp) on the wire. `uid` is the stable per-player id
///   from config/game_config.hpp's `player_uid`, so the server's stats accumulator
///   (server/game_server.hpp) can re-attach a reconnect to its existing row; 0 = no stable
///   identity announced, never merged with anyone else's stats. Unauthenticated: any value is
///   wire-legal, so it is advisory only (see GameServer::setAgentUid). An agent without an
///   identity in the roster is a bot; the render derives "bot_<suit>" for it.
struct AgentIdentity {
    std::uint64_t agent_id = 0;
    std::string name;
    Color body_color{0, 0, 0, 255};
    Color effect_color{0, 0, 0, 255};
    std::uint64_t uid = 0;
};

}  // namespace unbound
