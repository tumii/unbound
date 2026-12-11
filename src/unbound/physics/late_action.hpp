/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <span>

#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/state/agent.hpp"

// The data stepWorld judges a late action with: past worlds' agents a late round is judged against,
// and the velocity changes a late action made on its own author that stepWorld back-dates.
namespace unbound {

/// \brief The agents of one world already produced at `tick` (after its whole step), against which
///   stepWorld judges what a late action did at that tick.
/// \detail Non-owning: `agents` must stay valid for the stepWorld call that receives it. A server
///   hands its recorded history, a client's replay its own predicted and replayed ticks.
struct LateJudgeFrame {
    /// The tick of the world these agents are from (that world's `WorldState::tick`).
    TickPoint tick = tickFromNanos(0);
    /// That world's agents, in its own order (`WorldState::agents`).
    std::span<PlayerState const> agents;
};

/// \brief One velocity change a late action made on its own author at the produced tick, as of
///   the tick it belongs to: agent `agent_id`'s velocity changed by `velocity_delta` for an effect
///   the in-time action would have had at `tick`.
struct LateImpulse {
    /// The author whose velocity changed (`spawn.agent_id`).
    std::uint64_t agent_id = 0;
    /// The tick the change belongs to (the action's tick, or the catch-up tick it happened at);
    /// before the produced tick for a late change.
    TickPoint tick = tickFromNanos(0);
    /// The velocity change itself, already applied to the author at the produced tick.
    Vec3<Speed> velocity_delta{};
};

}  // namespace unbound
