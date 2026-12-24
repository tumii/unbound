/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>

// The connection limits of one session: the player places the config schema, the host and the
// server-browser info share, the spectator places beside them, and the sum the transport's peer
// table is sized from.
namespace unbound {

/// \brief The upper bound of `max_players`: a session has at most this many player places (a
///   listen-server's host holds one).
/// \detail The config field `max_players` accepts 1..k_max_players_limit (an out-of-range value
///   warns and falls back to the default); `GameHost::configureServerInfo` clamps to
///   0..k_max_players_limit. Admission also counts the spectator places (spectatorPlaces). It fits
///   the uint8 `ServerInfoData::max_players` wire field.
inline constexpr int k_max_players_limit = 128;

/// \brief Spectator places a server offers beside its player places unless configured otherwise.
inline constexpr int k_default_max_spectators = 8;

/// \brief The most connections (players and spectators) a session with a player limit
///   (`max_players` > 0) admits.
/// \detail The largest player count with the default spectator places always fits. The transport's
///   peer table (UdpChannel::k_max_peers) is sized from it.
inline constexpr int k_max_connections = k_max_players_limit + k_default_max_spectators;
static_assert(k_max_connections <= 255, "the server info counts connections in a u8");

/// \brief The spectator places a session really offers: `max_spectators`, lowered to what
///   k_max_connections leaves beside `max_players`. Players win.
/// \detail `max_players` counts as clamped to 0..k_max_players_limit. The result is
///   `max_spectators` clamped to 0..min(k_max_players_limit, k_max_connections - max_players).
///   Pure; total for every int.
[[nodiscard]] constexpr int spectatorPlaces(int max_players, int max_spectators) {
    int const players = std::clamp(max_players, 0, k_max_players_limit);
    return std::clamp(max_spectators, 0,
                      std::min(k_max_players_limit, k_max_connections - players));
}

}  // namespace unbound
