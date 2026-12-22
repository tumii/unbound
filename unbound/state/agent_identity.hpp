/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <span>
#include <string>

#include "unbound/common/color.hpp"
#include "unbound/common/gender.hpp"

// Who an agent is to the players, as pure data.
namespace unbound {

/// \brief Who an agent is to the players: its display name, body and effect colours, an
///   advisory uid and its gender. Sent on join and on change (k_player_info, k_roster,
///   k_roster_batch), never per snapshot.
/// \detail `agent_id` names the agent in the world (`AgentSpawn::agent_id`); a k_player_info
///   payload does not carry it (the server knows the sender), so a decoded one has 0.
///   `body_color` and `effect_color` (the skiing glow and jet trail tint) travel as r, g, b; the
///   wire never carries alpha, which a decoded identity has at 255. `name` is capped at
///   `k_max_player_name_bytes` (net/messages.hpp) on the wire. A decoded name is untrusted bytes:
///   a player chose it, it may be cut inside a character and may hold NUL, control bytes or
///   invalid UTF-8. The codec passes it on unchanged. It is cleaned (cleanPlayerName) where the
///   host takes it in (GameHost) and where a client builds its view (SessionViewBuilder); drawing
///   code does not clean it. `uid` is the stable
///   per-player id from config/game_config.hpp's `player_uid`, so the server's stats accumulator
///   (server/game_server.hpp) can re-attach a reconnect to its existing row; 0 = no stable identity
///   announced, never merged with anyone else's stats. Unauthenticated: any value is wire-legal, so
///   it is advisory only (see GameServer::setAgentUid). An agent without an identity in the roster
///   is a bot; the render derives "bot_<suit>" for it. `gender` (last member, default `k_male`)
///   chooses the body and voice the agent is drawn and voiced with; it travels as one byte
///   `toUnderlying(gender)`, and a decoder rejects a byte `>= k_gender_count`. A bot's gender is
///   `botGender(agent_id)` (see `agentGender`).
struct AgentIdentity {
    std::uint64_t agent_id = 0;
    std::string name;
    Color body_color{0, 0, 0, 255};
    Color effect_color{0, 0, 0, 255};
    std::uint64_t uid = 0;
    Gender gender = Gender::k_male;
};

/// \brief The gender agent `agent_id` is drawn and voiced with: the `gender` of the first entry
///   of `roster` whose `agent_id` equals it; `botGender(agent_id)` when no entry has it (an empty
///   roster included). An entry wins over the parity rule in both directions. Pure.
[[nodiscard]] inline Gender agentGender(std::span<AgentIdentity const> roster,
                                        std::uint64_t agent_id) {
    for (AgentIdentity const& entry : roster) {
        if (entry.agent_id == agent_id) {
            return entry.gender;
        }
    }
    return botGender(agent_id);
}

}  // namespace unbound
