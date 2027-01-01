/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "unbound/game/game_mode.hpp"

namespace unbound {

/// \brief Whether a match of `mode` puts the flags of k_flag zones into the world, so that those
///   zones can be captured: true for k_ctf only. Pure.
[[nodiscard]] constexpr bool modePlaysZoneFlags(ModeKind mode) { return mode == ModeKind::k_ctf; }

}  // namespace unbound
