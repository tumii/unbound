/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>

namespace unbound {
inline namespace game {

/// \brief What stepWorld must react to about a match in progress, with no dependency on the
///   server's PhaseClock that drives it.
/// \detail DATA, not algorithm. Rides on WorldState like movement_constraint's constraint, not
///   serialized -- the server announces it and the client re-applies it after every applySnapshot.
enum class MatchPhase : std::uint8_t {
    k_warmup,
    k_live,
    k_intermission,
};

}  // namespace game
}  // namespace unbound
