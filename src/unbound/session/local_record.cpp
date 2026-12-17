/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/local_record.hpp"

#include <algorithm>
#include <utility>

#include "src/unbound/server/game_host.hpp"
#include "src/unbound/server/record_feed.hpp"

namespace unbound {

namespace {

/// \brief Appends `bytes` to `out` and remembers them in `last` when `all` or they differ from
///   `last`.
void emitConvergent(std::vector<std::vector<std::byte>>& out, std::vector<std::byte>& last,
                    std::vector<std::byte> bytes, bool all) {
    if (!all && bytes == last) return;
    last = bytes;
    out.push_back(std::move(bytes));
}

}  // namespace

std::vector<std::vector<std::byte>> LocalRecordFeed::afterTick(
    GameServer const& server, LocalRecordFacts const& facts, std::span<ChatLine const> chat,
    std::span<VoiceDelivery const> voice) {
    std::vector<std::vector<std::byte>> out;
    std::vector<AgentLoadoutEntryData> const& loadouts = server.loadoutChanges();
    for (std::size_t first = 0; first < loadouts.size(); first += 255) {
        std::size_t const last = std::min(first + 255, loadouts.size());
        out.push_back(encodeAgentLoadouts(std::vector<AgentLoadoutEntryData>(
            loadouts.begin() + static_cast<std::ptrdiff_t>(first),
            loadouts.begin() + static_cast<std::ptrdiff_t>(last))));
    }
    for (MatchEventData const& event : server.matchEvents()) {
        out.push_back(encodeMatchEvent(event));
    }
    for (MatchSummary const& summary : server.matchSummaries()) {
        out.push_back(encodeMatchSummary(summary));
    }
    for (std::vector<std::byte>& datagram : recordedGameEventDatagrams(server.events(), 0)) {
        out.push_back(std::move(datagram));
    }
    for (ChatLine const& line : chat) out.push_back(encodeChatLine(line));
    for (VoiceDelivery const& delivery : voice) out.push_back(encodeVoiceLine(delivery));

    bool const all = m_calls % k_roster_rebroadcast_ticks == 0;
    ++m_calls;
    MatchStateData match_state = server.matchStateData();
    match_state.mode_changes = facts.mode_changes;
    emitConvergent(out, m_last_roster, encodeRoster(facts.roster), all);
    if (all) {
        out.push_back(encodeSpawnMarkers({}));
        out.push_back(encodeStats(scoreEntries(server)));
    }
    emitConvergent(out, m_last_session, encodeSessionInfo(facts.session), all);
    emitConvergent(out, m_last_match_state, encodeMatchState(match_state), all);
    emitConvergent(
        out, m_last_sim_rules,
        encodeSimRules(SimRulesData{server.match().phase, server.state().rules.friendly_fire}),
        all);
    return out;
}

void LocalRecordFeed::reset() {
    m_calls = 0;
    m_last_roster.clear();
    m_last_session.clear();
    m_last_match_state.clear();
    m_last_sim_rules.clear();
}

}  // namespace unbound
