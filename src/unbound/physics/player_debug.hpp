#pragma once

#include <cstdint>
#include <span>

#include "src/unbound/core/types.hpp"

namespace unbound {

/// \brief Debug/visualization only, not authoritative physics state: the force-vector breakdown
///   of one agent's most recent step(), in mm/s^2 (ground_normal is a unit vector, not an
///   acceleration).
/// \detail Never part of `PlayerState`: step() returns it beside the next state (`AgentStep`),
///   and stepWorld hands it out through its optional `debug_out` side channel only.
///   `ground_height_mm` is the ground height sampled at the tick's final position;
///   `jet_clearance_mm` is the distance `clearanceAlong` found along a thrust-vectoring jet's
///   exhaust this tick, -1.0 when that branch did not run or nothing was hit within
///   `k_jet_ground_effect_range_mm` (physics/jet_ground_effect.hpp).
struct PlayerDebugInfo {
    Vec3d gravity_accel;
    Vec3d movement_accel;
    Vec3d air_drag_accel;
    Vec3d thrust_accel;
    Vec3d net_accel;
    Vec3d ground_normal;
    double ground_height_mm = 0.0;
    double jet_clearance_mm = -1.0;
};

/// \brief One agent's debug info for one tick, keyed by its stable `PlayerState::agent_id`.
struct AgentDebugSample {
    std::uint64_t agent_id = 0;
    PlayerDebugInfo info;
};

/// \brief The debug info of `agent_id` among `samples` (the first match), or a
///   default-constructed `PlayerDebugInfo` when no sample names it.
[[nodiscard]] inline PlayerDebugInfo agentDebugOf(std::span<AgentDebugSample const> samples,
                                                  std::uint64_t agent_id) {
    for (AgentDebugSample const& sample : samples) {
        if (sample.agent_id == agent_id) return sample.info;
    }
    return PlayerDebugInfo{};
}

}  // namespace unbound
