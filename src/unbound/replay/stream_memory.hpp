/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <vector>

#include "src/unbound/net/messages.hpp"
#include "src/unbound/replay/replay_format.hpp"

namespace unbound::replay {

/// \brief The seven message types the host restates on a cadence (k_roster, k_spawn_markers,
///   k_stats, k_session_info, k_match_state, k_sim_rules, k_spectators); true for exactly those.
[[nodiscard]] bool isConvergentMessage(MessageType type);

/// \brief Whether a received or fed datagram of `type` is written to a `role` recording.
/// \detail Both roles: the seven convergent types, k_chat_line, k_match_event, k_match_summary,
///   k_agent_loadouts, k_game_events, k_voice_line. k_client only, in addition: k_hit_confirm,
///   k_team_assigned.
///   False for every other type (including k_welcome, k_snapshot, which becomes a world
///   record, and k_actions, which a client records only through Recorder::recordOwnActions).
[[nodiscard]] bool isRecordedMessage(Role role, MessageType type);

/// \brief What a recording that starts now needs from before it started: the latest datagram of
///   each convergent type, and the viewer.
/// \detail Fed by its owner for the whole session, recording or not. Starts empty, with no viewer.
class StreamMemory {
   public:
    /// \brief A convergent datagram replaces the stored one of its type (a copy is kept); anything
    ///   else, and any datagram `messageType` rejects (empty, unknown type byte), is ignored. The
    ///   payload is not decoded.
    void observeMessage(std::vector<std::byte> const& datagram);

    /// \brief Sets the viewer; `nullopt` clears it.
    void setViewer(std::optional<std::uint64_t> agent_id);

    /// \brief The stored convergent datagrams, at most one per type, in ascending MessageType
    ///   order.
    [[nodiscard]] std::vector<std::vector<std::byte>> convergentMessages() const;

    /// \brief The viewer last set (nullopt when never set or cleared).
    [[nodiscard]] std::optional<std::uint64_t> viewer() const { return m_viewer; }

   private:
    std::map<MessageType, std::vector<std::byte>> m_convergent;
    std::optional<std::uint64_t> m_viewer;
};

}  // namespace unbound::replay
