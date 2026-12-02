/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <vector>

#include "src/unbound/physics/solid_set.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/rules.hpp"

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
///   modified. `solids` is the tick's solids as stepWorld builds them, normally
///   `SolidSet{map, deployableSolids(world.deployables)}`; a set with or without a structure grid
///   gives the same preview. Pure: equal inputs give equal outputs.
[[nodiscard]] TrajectoryPreview predictTrajectory(PlayerState const& start,
                                                  PlayerControls const& held, TickPoint start_tick,
                                                  GameMap const& map,
                                                  MovementConstraint const& constraint,
                                                  SolidSet solids, int ticks, int sample_every);

/// \brief Horizontal speed (mm/s) from which a grounded agent is assumed to keep running
///   (`inferHeldControls`). Engineering choice: below walking pace a target counts as standing.
inline constexpr double k_infer_run_min_speed_mm_s = 1000.0;

/// \brief Half-width of each of the eight free-heading direction sectors in `inferHeldControls`,
///   as a fraction of the horizontal speed: sin(22.5 deg).
inline constexpr double k_infer_sector_half_width = 0.38268343236508978;

/// \brief The controls an agent is assumed to hold when its input is unknown (a remote agent).
/// \detail Always: jet_held = body.jetting, ski_held = body.skiing, attach_held =
///   body.ski_locked, view_yaw / view_pitch = look, thrust_z 0,
///   aim_target empty, laser_held false, tick 0, and every other field default.
///   Movement keys are all false unless the agent runs: `body.grounded`, not `body.skiing`, and
///   horizontal speed `|v.xy| >= k_infer_run_min_speed_mm_s` (`v = body.velocity` in mm/s; the
///   threshold itself counts as running). For a runner:
///   - `constraint.clamped()`: with `x = dot(v.xy, slice.direction.xy)`: `move_right` iff
///     `x > 0`, `move_left` iff `x < 0`; forward/back false. (`x == 0`, a runner moving straight
///     across the slice, sets no key.)
///   - free heading: with `h = yawFromQuantum(look.view_yaw)`, `f = dot(v.xy, (cos h, sin h))`,
///     `r = dot(v.xy, (sin h, -cos h))` and `c = k_infer_sector_half_width * |v.xy|`:
///     `move_forward` iff `f > c`, `move_back` iff `f < -c`, `move_right` iff `r > c`,
///     `move_left` iff `r < -c`. So one or two keys are set (the eight-way direction nearest the
///     velocity; a velocity exactly on a sector edge may get either neighbour), never opposite
///     ones together. The keys are relative to the view yaw, not the world axes.
///   An airborne, skiing or slower agent gets no movement key: direction keys are not observable
///   in the state, so an airborne strafer's or thruster's path is wrong by design. `skiing` is
///   false while airborne, so an airborne skier is predicted to land
///   without ski held. Pure.
/// \todo ISSUE 26-09-30-31 Ground-target prediction jet inference and overlay test
[[nodiscard]] PlayerControls inferHeldControls(PlayerState const& state,
                                               MovementConstraint const& constraint);

}  // namespace unbound
