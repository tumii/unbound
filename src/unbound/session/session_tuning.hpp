/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

// Session tuning constants shared by the server threads.

#include <cstdint>

#include "src/unbound/shell/killcam.hpp"
#include "unbound/common/units.hpp"
#include "unbound/kinematics/tuning.hpp"

namespace unbound {

/// \brief How often a server sends a snapshot to each client, in Hz: every
///   k_snapshot_period_ticks ticks.
inline constexpr int k_snapshot_hz = 20;

/// \brief Ticks between two cadence snapshots: the tick rate (1 s / k_physics_tick_ns) over
///   k_snapshot_hz; every server session (local, listen host, dedicated) runs its GameHost on it.
inline constexpr int k_snapshot_period_ticks =
    static_cast<int>(1'000'000'000 / k_physics_tick_ns / k_snapshot_hz);
static_assert(1'000'000'000 % k_physics_tick_ns == 0 &&
              (1'000'000'000 / k_physics_tick_ns) % k_snapshot_hz == 0);

static_assert(toNanos(app::k_killcam_round_end_slack_ns) == 1'000'000'000 / k_snapshot_hz);

}  // namespace unbound
