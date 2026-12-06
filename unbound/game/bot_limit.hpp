/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>

namespace unbound {

/// \brief Most bots a session's roster may hold: the `bots` config field's upper bound, the
///   `/bot spawn` cap and the executors' withinBotCap bound.
inline constexpr std::size_t k_max_bots = 32;

}  // namespace unbound
