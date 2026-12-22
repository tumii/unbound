/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/replay/stream_memory.hpp"

#include <exception>

namespace unbound::replay {

bool isConvergentMessage(MessageType type) {
    switch (type) {
        case MessageType::k_roster:
        case MessageType::k_spawn_markers:
        case MessageType::k_stats:
        case MessageType::k_session_info:
        case MessageType::k_match_state:
        case MessageType::k_sim_rules:
        case MessageType::k_spectators:
            return true;
        default:
            return false;
    }
}

bool isRecordedMessage(Role role, MessageType type) {
    if (isConvergentMessage(type)) return true;
    switch (type) {
        case MessageType::k_chat_line:
        case MessageType::k_match_event:
        case MessageType::k_match_summary:
        case MessageType::k_agent_loadouts:
        case MessageType::k_game_events:
        case MessageType::k_voice_line:
            return true;
        case MessageType::k_hit_confirm:
        case MessageType::k_team_assigned:
            return role == Role::k_client;
        default:
            return false;
    }
}

void StreamMemory::observeMessage(std::vector<std::byte> const& datagram) {
    MessageType type{};
    try {
        type = messageType(datagram);
    } catch (std::exception const&) {
        return;
    }
    if (!isConvergentMessage(type)) return;
    m_convergent[type] = datagram;
}

void StreamMemory::setViewer(std::optional<std::uint64_t> agent_id) { m_viewer = agent_id; }

std::vector<std::vector<std::byte>> StreamMemory::convergentMessages() const {
    std::vector<std::vector<std::byte>> messages;
    messages.reserve(m_convergent.size());
    for (auto const& [type, datagram] : m_convergent) messages.push_back(datagram);
    return messages;
}

}  // namespace unbound::replay
