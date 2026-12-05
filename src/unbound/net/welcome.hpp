/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "unbound/state/world.hpp"

namespace unbound {

/// \brief The world a client rebuilds from at a Welcome within the same session: `welcome`
///   (tick, head fields, flags and its agents), plus every agent of `previous` whose agent_id no
///   agent of `welcome` has (appended in `previous`'s order), and `previous`'s deployables and
///   rubber patches; no projectiles or explosions. Pure.
/// \detail An empty `previous` gives `welcome`'s agents, head fields and flags, with no
/// projectiles,
///   explosions, deployables or rubber patches.
[[nodiscard]] WorldState mergeWelcomeWorld(WorldState welcome, WorldState const& previous);

}  // namespace unbound
