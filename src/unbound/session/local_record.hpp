/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

// Local play's record feed: the server-role messages a recording of an in-process GameServer gets
// each tick, the ones a GameHost queues for its own recording.

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "src/unbound/net/messages.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/world/chat.hpp"
#include "unbound/game/voice_line.hpp"
#include "unbound/state/agent_identity.hpp"

namespace unbound {

/// \brief What a local recording states that its GameServer does not know.
struct LocalRecordFacts {
    std::vector<AgentIdentity> roster;  ///< the named players, as published to the view
    SessionInfoData session;            ///< constraint, respawn delay, map
    std::uint32_t mode_changes = 0;     ///< `/mode` commands run so far
};

/// \brief Local play's record feed: the server-role messages a GameHost would queue
///   (GameHost::setRecordFeed), built from an in-process GameServer.
class LocalRecordFeed {
   public:
    /// \brief The datagrams of the tick `server` just ran, in this order: k_agent_loadouts of
    ///   loadoutChanges() (at most 255 rows each, none when it is empty); one k_match_event per
    ///   matchEvents(); one k_match_summary per matchSummaries(); recordedGameEventDatagrams(
    ///   events(), 0); one k_chat_line per `chat` entry; one k_voice_line (encodeVoiceLine) per
    ///   `voice` entry, in order; then convergent messages.
    /// \detail Convergent group, in order: roster (facts.roster), spawn markers (always empty),
    ///   stats (scoreEntries), session info (facts.session), match state (matchStateData() with
    ///   mode_changes = facts.mode_changes), sim rules (match().phase,
    ///   state().rules.friendly_fire). The first call after construction or reset(), and every
    ///   k_roster_rebroadcast_ticks-th call counted from it, emits all six. Any other call emits
    ///   only those of roster, session info, match state and sim rules whose bytes differ from the
    ///   ones last emitted, never spawn markers or stats.
    /// \pre `server.tick()` has run at least once.
    [[nodiscard]] std::vector<std::vector<std::byte>> afterTick(
        GameServer const& server, LocalRecordFacts const& facts, std::span<ChatLine const> chat,
        std::span<VoiceDelivery const> voice);

    /// \brief Makes the next afterTick a first call (a new map recording).
    void reset();

   private:
    std::uint64_t m_calls = 0;
    std::vector<std::byte> m_last_roster;
    std::vector<std::byte> m_last_session;
    std::vector<std::byte> m_last_match_state;
    std::vector<std::byte> m_last_sim_rules;
};

}  // namespace unbound
