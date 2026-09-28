#pragma once

#include <span>
#include <vector>

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/agent_input.hpp"
#include "src/unbound/physics/movement_constraint.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/world/map_data.hpp"

namespace unbound {

/// \brief How many ticks a trajectory preview covers (2 s at 100 Hz, draft "trajectory length").
inline constexpr int k_trajectory_preview_ticks = 200;
/// \brief Every how many ticks a trajectory preview records a centre.
inline constexpr int k_trajectory_sample_ticks = 5;

/// \brief A predicted path: capsule centres (mm, world) at the sampled ticks, and the capsule
///   radius of the agent's suit.
struct TrajectoryPreview {
    std::vector<Vec3<Length>> centers;
    Length radius;
};

/// \brief The path `start` takes over `ticks` ticks if it keeps `held` pressed and does nothing
///   else, through the real step() against `map`, `constraint` and `solids`.
/// \pre `ticks >= 1`; `sample_every >= 1`; `start.suit_type` valid.
/// \detail Step k (1..ticks) calls step(state_{k-1}, PlayerInputState{held_k, PlayerIntents{}},
///   start_tick + k ticks, map, constraint, solids) where held_k is `held` with its `tick` set to
///   start_tick + k ticks (one tick = k_physics_tick_ns); state_0 = start. Only step() runs:
///   none of stepWorld's other passes does, so the path diverges from the real one wherever
///   they would act -- no other agent, projectile, explosion or flag exists, no agent/agent
///   collision is resolved, the grapple tether (applyGrappleTethers) never pulls, and impact
///   damage is never applied (step()'s impact demand is dropped), so the agent is never pruned
///   (a lethal impact still yields a path). `centers` holds the capsule centre of state_k (its feet
///   plus suit::describe(suit).height / 2 up) for k = 0, sample_every, 2*sample_every, ... and
///   always for k = ticks, in that order, without repeating k = ticks: ceil(ticks / sample_every) +
///   1 entries. `radius` is suitCapsule(start.suit_type).radius_mm. `start` is copied, never
///   modified. Pure: equal inputs give equal outputs.
[[nodiscard]] TrajectoryPreview predictTrajectory(PlayerState const& start,
                                                  PlayerControls const& held, TickPoint start_tick,
                                                  GameMap const& map,
                                                  MovementConstraint const& constraint,
                                                  std::span<StructurePrimitive const> solids,
                                                  int ticks, int sample_every);

/// \brief The controls an agent is assumed to hold when its input is unknown (a remote agent):
///   jet_held = body.jetting, ski_held = body.skiing, attach_held = body.structure_supported ||
///   body.wall_supported, view_yaw / view_pitch = look, every move key false, thrust_z 0,
///   aim_target empty, tick 0.
/// \detail Direction keys are not observable in the state, so a strafing or thrusting target's
///   path is wrong by design (developer 2026-09-28). `skiing` is false while airborne, so an
///   airborne skier is predicted to land without ski held. Velocity is ignored.
[[nodiscard]] PlayerControls inferHeldControls(PlayerState const& state);

}  // namespace unbound
