/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>

#include "unbound/common/units.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/controls.hpp"

namespace unbound {

/// \brief Whether an authored action tagged `action_tick` can no longer be accepted by a server
///   whose newest produced tick is `world_tick`: `toNanos(action_tick) <= toNanos(world_tick) -
///   k_action_late_window_ticks * k_physics_tick_ns`. The one rule behind the server's
///   k_too_late range check (GameServer::queueActions), the client's action-log expiry
///   (GameClient::applySnapshot) and ActionOutbox::expire. Pure.
/// \pre `0 <= toNanos(world_tick) <= 2^62`. Any action tick is allowed (no overflow).
/// \detail Lateness exactly k_action_late_window_ticks (action at world - 20 ticks) gives true;
///   one tick less late (world - 19 ticks) gives false; any action after world_tick gives false.
[[nodiscard]] constexpr bool actionPastLateWindow(TickPoint action_tick, TickPoint world_tick) {
    return toNanos(action_tick) <=
           toNanos(world_tick) - std::int64_t{k_action_late_window_ticks} * k_physics_tick_ns;
}

}  // namespace unbound
