/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <optional>
#include <string>

#include "unbound/game/player_limit.hpp"

// The warning a server config earns when its player and spectator places do not fit one session.
// Header-only leaf.
namespace unbound {

/// \brief The warning a server config earns when its player and spectator places do not fit one
///   session: nullopt when `max_players + max_spectators <= k_max_connections`; else
///   "max_players + max_spectators is over <limit> (<P> + <S>): the server offers <F> spectator
///   places", with limit = k_max_connections, P and S the two arguments and
///   F = spectatorPlaces(P, S), all decimal, on one line.
/// \detail Pure.
/// \pre Both values are inside their config ranges (1..k_max_players_limit and
///   0..k_max_players_limit); otherwise the text is unspecified.
[[nodiscard]] inline std::optional<std::string> connectionLimitWarning(int max_players,
                                                                       int max_spectators) {
    if (max_players + max_spectators <= k_max_connections) return std::nullopt;
    return "max_players + max_spectators is over " + std::to_string(k_max_connections) + " (" +
           std::to_string(max_players) + " + " + std::to_string(max_spectators) +
           "): the server offers " + std::to_string(spectatorPlaces(max_players, max_spectators)) +
           " spectator places";
}

}  // namespace unbound
