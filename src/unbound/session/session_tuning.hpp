/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

// Session tuning constants shared by the server threads.

#include "src/unbound/shell/killcam.hpp"
#include "unbound/common/units.hpp"

namespace unbound {

/// \brief How often a server sends a snapshot to each client, in Hz: every 100 / k_snapshot_hz
///   ticks.
inline constexpr int k_snapshot_hz = 20;

// ISSUE 26-07-03-00 Move session tuning constants into GameConfig
static_assert(toNanos(app::k_killcam_round_end_slack_ns) == 1'000'000'000 / k_snapshot_hz);

}  // namespace unbound
