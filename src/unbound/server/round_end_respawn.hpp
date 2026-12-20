/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <vector>

#include "src/unbound/server/game_server.hpp"

namespace unbound {

/// \brief The agents a slice-wars round end left without a body that get a held body this
///   tick: the current duelists (GameServer::isDuelist) with no body after the last tick(), in
///   ladder order (the order MatchState keeps its ladder entries), when the server runs
///   k_slice_wars with a valid layout (sliceWarsFront() has a value) and the last tick()'s
///   matchEvents() hold a k_round_end; empty otherwise.
/// \detail Every slice-wars round end (a survivor, a draw, the round clock, a capture, a
///   map-clock end during live) emits k_round_end in the tick whose reset removes every
///   duelist's body. Bots are included; each caller answers only its humans. "No body" is no
///   agent with that id in state().agents. Pure over the server's public state.
/// \pre Between ticks, after the tick whose round end is asked about.
[[nodiscard]] std::vector<std::uint64_t> roundEndRespawnIds(GameServer const& server);

}  // namespace unbound
