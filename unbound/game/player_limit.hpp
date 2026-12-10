/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

// The largest player count a session admits: the one bound the config schema, the host's
// admission and the server-browser info share.
namespace unbound {

/// \brief The upper bound of `max_players`: a session admits at most this many players
///   (a listen-server's host counts as one).
/// \detail The config field `max_players` accepts 1..k_max_players_limit (an out-of-range value
///   warns and falls back to the default); `GameHost::configureServerInfo` clamps to
///   0..k_max_players_limit. It fits the uint8 `ServerInfoData::max_players` wire field.
inline constexpr int k_max_players_limit = 128;

}  // namespace unbound
