/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/server/record_feed.hpp"

#include <algorithm>
#include <cstdint>
#include <map>
#include <string>
#include <utility>

#include "src/unbound/net/game_events.hpp"
#include "unbound/game/player_role.hpp"
#include "unbound/state/match_counts.hpp"
#include "unbound/state/match_stats.hpp"

namespace unbound {

namespace {

/// \brief The counts of agent `id`: `midairs` as given, the others from its row in `match_rows`,
///   0 without a row. Pure.
MatchCounts matchCountsOf(std::uint64_t id, std::int64_t midairs,
                          std::map<std::uint64_t, MatchStatsRow> const& match_rows) {
    MatchCounts counts{.midairs = midairs};
    auto const found = match_rows.find(id);
    if (found == match_rows.end()) return counts;
    MatchStatsRow const& row = found->second;
    counts.assists = row.assists;
    counts.capture_assists = row.capture_assists;
    counts.grabs = row.grabs;
    counts.carrier_kills = row.carrier_kills;
    counts.carrier_assists = row.carrier_assists;
    counts.spotted_carriers = row.spotted_carriers;
    return counts;
}

}  // namespace

std::vector<ScoreEntryData> scoreEntries(GameServer const& server) {
    std::vector<ScoreEntryData> entries;
    entries.reserve(server.stats().size());
    for (auto const& [id, s] : server.stats()) {
        std::int64_t const score = server.scoreboardScore(id);
        std::string name = server.nameOf(id);
        if (name.size() > k_max_player_name_bytes) name.resize(k_max_player_name_bytes);
        entries.push_back(ScoreEntryData{
            id, s.kills, s.deaths, s.damage_dealt, s.damage_taken, s.top_speed_mm_s, s.captures,
            s.returns, score, server.teamOf(id), server.agentRole(id).value_or(PlayerRole::k_flex),
            std::move(name), server.isPresent(id),
            matchCountsOf(id, s.midairs, server.matchStats().match.rows)});
    }
    return entries;
}

std::vector<std::vector<std::byte>> recordedGameEventDatagrams(WorldStepEvents const& events,
                                                               std::uint32_t map_generation) {
    std::vector<NetGameEvent> recorded = toNetEvents(events);
    std::vector<NetGameEvent> const bounces = bounceNetEvents(events.bounces);
    recorded.insert(recorded.end(), bounces.begin(), bounces.end());
    std::vector<std::vector<std::byte>> datagrams;
    for (std::size_t first = 0; first < recorded.size(); first += k_max_game_events_per_message) {
        std::size_t const last = std::min(first + k_max_game_events_per_message, recorded.size());
        datagrams.push_back(encodeGameEvents(
            std::vector<NetGameEvent>(recorded.begin() + static_cast<std::ptrdiff_t>(first),
                                      recorded.begin() + static_cast<std::ptrdiff_t>(last)),
            map_generation));
    }
    return datagrams;
}

}  // namespace unbound
