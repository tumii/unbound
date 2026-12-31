/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

// The record-feed builders every server-role recording shares: the scoreboard rows and one tick's
// game-event datagrams.

#include <cstddef>
#include <cstdint>
#include <vector>

#include "src/unbound/net/messages.hpp"
#include "src/unbound/server/game_server.hpp"
#include "unbound/state/events.hpp"

namespace unbound {

/// \brief One scoreboard row per entry of `server.stats()`, in its order.
/// \detail score = scoreboardScore, team = teamOf, role = agentRole or k_flex, name = nameOf cut
///   byte-wise to k_max_player_name_bytes (encodeStats' own precondition), present = isPresent;
///   counts.midairs = the stats entry's midairs; the other counts = matchStats().match.rows of the
///   id, 0 without a row.
///   A server without stats rows gives an empty list.
[[nodiscard]] std::vector<ScoreEntryData> scoreEntries(GameServer const& server);

/// \brief The k_game_events datagrams a recording gets for one tick: toNetEvents(events) followed
///   by bounceNetEvents(events.bounces), in runs of at most k_max_game_events_per_message, each
///   stamped with `map_generation`; empty for a tick with neither. Every position is absolute:
///   no event has from_launch.
[[nodiscard]] std::vector<std::vector<std::byte>> recordedGameEventDatagrams(
    WorldStepEvents const& events, std::uint32_t map_generation);

}  // namespace unbound
