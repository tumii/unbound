/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "src/unbound/route/route.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/world.hpp"

// Following one route: the closed-loop follower that turns an agent's state into this tick's input,
// the leg rules it steers by, and the run stepper that produces a route's ticks one at a time
// through the pure stepWorld.

namespace unbound::route {

/// \brief The two stands a route of `team` runs between: own = the first stand of `team`, enemy =
///   the first stand of the other numbered team (3 - team), from initialFlags(map), mm.
/// \pre team in {1, 2}.
/// \detail Returns nullopt when either stand is missing (not a two-flag map). Pure.
[[nodiscard]] std::optional<RouteStands> routeStands(GameMap const& map, std::uint8_t team);

/// \brief The follower's memory between ticks: current leg, calls made on it, carrying, jet
///   hysteresis, pending disc, jump countdown, current yaw (unset until the first call).
/// \detail `jump_in`: calls until the pending jump, -1 when none; the call that finds it 0 presses
///   jump.
struct FollowerState {
    std::size_t leg = 0;
    std::int32_t leg_ticks = 0;
    bool carrying = false;
    bool jetting = false;
    bool disc_pending = false;
    std::int32_t jump_in = -1;
    std::uint16_t yaw = 0;
    bool yaw_set = false;
    friend bool operator==(FollowerState const&, FollowerState const&) = default;
};

/// \brief The follower's state at the start of `route`: leg 0, no ticks, not carrying, jet off,
///   disc_pending = policies[0].disc, no pending jump, yaw unset.
/// \pre routeShapeValid(route).
[[nodiscard]] FollowerState startFollower(Route const& route);

/// \brief This tick's input for `agent` following `route`; advances `*state`.
/// \pre routeShapeValid(route); `agent` alive; `max_energy > 0`; `state` from startFollower and
///   only advanced by followRoute/noteFlagEvents.
/// \detail Leg targets (A = approach.size(), R = ret.size()): leg i < A targets approach[i], leg A
///   the enemy stand, leg A+1+j targets ret[j], leg A+R+1 the own stand. Legs A and A+R+1 are the
///   final legs; the others are waypoint legs. Per call, in order:
///   (1) A waypoint leg advances to the next leg when the plan distance from the feet to its
///   waypoint is below k_leg_radius_mm and leg_ticks >= limits.min_leg_ticks; leg_ticks resets to
///   0 and the new leg's policy.disc sets disc_pending. Final legs never advance here (the enemy
///   stand's leg advances only by noteFlagEvents; a missed stand keeps the runner on it).
///   (2) The yaw turns toward the leg target by at most limits.max_yaw_step quanta (shortest way);
///   the first call sets it straight to the target. view_yaw = the yaw, view_pitch 0, move_forward
///   and ski_held always true.
///   (3) Jet hysteresis with the leg's policy: off -> on when energy * 100 > max_energy *
///   jet_on_pct; on -> off when energy * 100 < max_energy * jet_off_pct; otherwise unchanged.
///   (4) On a final leg within k_final_zone_mm in plan of its stand: the jet is forced on while
///   feet z < stand z + arrive_dz and energy > 0, and forced off while feet z > stand z + arrive_dz
///   + k_arrive_band_mm (arrive_dz: enemy_arrive_dz_mm on leg A, home_arrive_dz_mm on leg A+R+1).
///   When the horizontal velocity's component to the left of the feet-to-target line exceeds
///   k_drift_threshold_mm_s, move_right is set; when it is below -k_drift_threshold_mm_s,
///   move_left is set (neither with the feet exactly over the stand). Elsewhere both stay false.
///   (5) jet_held = the jet decision; thrust_z = 1 while jetting, else 0.
///   (6) A pending jump presses jump_pressed k_disc_jump_delay_ticks calls after its disc fired.
///   (7) A pending disc fires once the feet are less than k_disc_surface_mm above
///   spawnSurfaceHeight at the feet and shield * 100 >= k_shield_max_hitpoints *
///   k_disc_min_shield_pct: fire_pressed and fire_held set, aim_target = the surface point
///   k_disc_aim_behind_mm behind the feet along the current yaw (rounded to mm); disc_pending
///   clears. Other calls carry no aim_target and no fire.
///   leg_ticks then counts this call.
[[nodiscard]] PlayerInputState followRoute(Route const& route, RouteStands const& stands,
                                           GameMap const& map, PlayerState const& agent,
                                           std::int32_t max_energy, FollowerState* state);

/// \brief Applies one tick's flag events to the follower: a k_grabbed whose agent is `agent_id`
///   sets carrying and moves to the first return leg (leg A+1, the own-stand leg when R == 0),
///   leg_ticks 0, without touching disc_pending. Other events change nothing.
/// \pre `route` is the one `state` follows.
void noteFlagEvents(Route const& route, std::span<FlagEvent const> events, std::uint64_t agent_id,
                    FollowerState* state);

/// \brief Whether `leg` is a final leg of `route`: leg A (the enemy stand) or leg A+R+1 (the own
///   stand), A = approach.size(), R = ret.size(). Pure.
/// \pre routeShapeValid(route).
[[nodiscard]] bool isFinalLeg(Route const& route, std::size_t leg);

/// \brief The target of `leg`: approach[leg] for leg < A, stands.enemy for leg A, ret[leg-A-1] for
///   A < leg <= A+R, stands.own for leg A+R+1; waypoints at z 0, world mm. Pure.
/// \pre routeShapeValid(route); leg <= A + R + 1.
[[nodiscard]] StandPoint legTarget(Route const& route, RouteStands const& stands, std::size_t leg);

/// \brief A route run in progress: its world, follower, stands, the energy that scales the jet
///   hysteresis, and how many settle and run ticks it has stepped.
/// \detail `settle_yaw`: the view yaw of every settle tick. Fields change only through
///   stepRouteRun.
struct RouteRun {
    WorldState world;
    FollowerState follower;
    RouteStands stands;
    std::int32_t max_energy = 0;
    std::uint16_t settle_yaw = 0;
    std::int32_t settle_ticks = 0;
    std::int32_t run_ticks = 0;
};

/// \brief The run of `route` on `map` before its first tick.
/// \pre routeShapeValid(route); routeStands(map, route.team) has a value.
/// \detail `world`: rules.constraint = freeHeading(), flags = initialFlags(map), and one agent:
///   makeSpawnState(map, spawn_x_mm, spawn_y_mm, Loadout{route.suit, route.weapons}, 0 ns) with
///   agent_id k_ego_agent_id and team_id route.team; every other field default. `follower` =
///   startFollower(route); `stands` = *routeStands(map, route.team); `max_energy` = that agent's
///   energy; `settle_yaw` = the yaw quantum of the plan direction from that agent's feet to
///   legTarget(route, stands, 0) (the rule of followRoute's first call); settle_ticks = run_ticks
///   = 0. Spawn legality is not checked here (callers check spawnPickAllowed). Pure.
[[nodiscard]] RouteRun startRouteRun(GameMap const& map, Route const& route);

/// \brief The runner (the agent with agent_id k_ego_agent_id) in `run.world`, or nullptr when its
///   body is gone. Pure.
[[nodiscard]] PlayerState const* routeRunner(RouteRun const& run);

/// \brief Whether the next stepRouteRun is a settle tick.
/// \detail True when run_ticks == 0 and either settle_ticks == 0, or settle_ticks < k_settle_ticks
///   and the runner is present and not grounded. So a run settles for at least one and at most
///   k_settle_ticks ticks, and the first tick that leaves the runner grounded or gone ends the
///   settle. False once a run tick was stepped. Pure.
[[nodiscard]] bool routeSettling(RouteRun const& run);

/// \brief What one stepRouteRun applied and emitted.
/// \detail `input`: the runner's input of the tick. `events`: the tick's stepWorld events.
///   `settle`: whether it was a settle tick. `leg`, `carrying`: the follower's leg and carrying
///   after followRoute and before noteFlagEvents (a settle tick: the follower's, unchanged).
struct RouteStepResult {
    PlayerInputState input;
    WorldStepEvents events;
    bool settle = false;
    std::size_t leg = 0;
    bool carrying = false;
};

/// \brief Steps `run` by one tick.
/// \todo ISSUE 26-12-02-01 Route stepper: "equal results and next runs" has no checkable meaning
/// \pre routeShapeValid(route); `run` came from startRouteRun(map, route) and changed only through
///   stepRouteRun with the same map and route; routeRunner(*run) != nullptr.
/// \detail A settle tick (routeSettling(*run)): input = a default PlayerInputState with
///   controls.view_yaw = settle_yaw; world = stepWorld(world, {input}, map) with its events;
///   settle_ticks + 1. A run tick: input = followRoute(route, stands, map, *routeRunner(*run),
///   max_energy, &follower); leg and carrying read; world = stepWorld(world, {input}, map,
///   nullptr, &events); noteFlagEvents(route, events.flags, k_ego_agent_id, &follower);
///   run_ticks + 1. The world has the runner as its only agent, so the WorldInput has one entry.
///   Deterministic: equal runs, routes and maps give equal results and equal next runs.
[[nodiscard]] RouteStepResult stepRouteRun(GameMap const& map, Route const& route, RouteRun* run);

}  // namespace unbound::route
