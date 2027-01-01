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
///   hysteresis, pending jump, flick tick, current yaw (unset until the first call).
/// \detail `flick_tick`: the flick tick the next call emits, 0..k_flick_ticks-1, or -1 when no
///   flick runs. A jump_pending set while a flick runs restarts the flick at tick 0 once
///   followRoute's step (7) gates hold (step (7) does not wait for the flick to end).
struct FollowerState {
    std::size_t leg = 0;
    std::int32_t leg_ticks = 0;
    bool carrying = false;
    bool jetting = false;
    bool jump_pending = false;
    std::int32_t flick_tick = -1;
    std::uint16_t yaw = 0;
    bool yaw_set = false;
    friend bool operator==(FollowerState const&, FollowerState const&) = default;
};

/// \brief The follower's state at the start of `route`: leg 0, no ticks, not carrying, jet off,
///   jump_pending = (policies[0].jump != k_none), flick_tick -1, yaw unset.
/// \pre routeShapeValid(route).
[[nodiscard]] FollowerState startFollower(Route const& route);

/// \brief This tick's input for `agent` following `route`; advances `*state`.
/// \pre routeShapeValid(route); `agent` alive; `max_energy > 0`; `state` from startFollower and
///   only advanced by followRoute/noteFlagEvents.
/// \detail Leg targets (A = approach.size(), R = ret.size()): leg i < A targets approach[i], leg A
///   the enemy stand, leg A+1+j targets ret[j], leg A+R+1 the own stand. Legs A and A+R+1 are the
///   final legs; the others are waypoint legs. "Plan" is the plan distance from the feet to the
///   current leg's target; "the policy" is policies[leg] after step 1. Per call, in order:
///   (1) Advance. A waypoint leg advances to the next leg when plan < k_leg_radius_mm, leg_ticks
///   >= limits.min_leg_ticks, and, when its mode is k_high, the runner is grounded or plan <
///   k_high_advance_radius_mm. leg_ticks resets to 0; the new leg's jump != k_none sets
///   jump_pending. Final legs never advance here (the enemy stand's leg advances only by
///   noteFlagEvents; a missed stand keeps the runner on it).
///   (2) Yaw. The yaw turns toward the leg target by at most limits.max_yaw_step quanta (shortest
///   way); the first call sets it straight to the target. view_yaw = the yaw, view_pitch 0,
///   move_forward and ski_held true.
///   (3) Hysteresis. off -> on when energy * 100 > max_energy * jet_on_pct; on -> off when the
///   mode is k_high and energy <= 0, or the mode is not k_high and energy * 100 < max_energy *
///   jet_off_pct; otherwise unchanged.
///   (4) Mode, only outside the final zone (the final zone: a final leg with plan <
///   k_final_zone_mm). jet = the hysteresis state, then:
///   k_default: no change; thrust_z 1 while jetting.
///   k_low: thrust_z 0 while jetting. When leg < A+R+1 and policies[leg+1].mode == k_high, jet is
///   also false while energy <= reserve, reserve = max(0, max_energy * k_high_leg_reserve_pct /
///   100 - regen * plan / max(hspeed, k_reserve_min_hspeed_mm_s)), with regen =
///   suit::describe(agent's suit).energy_regen_per_second (energy per second), hspeed the
///   horizontal speed in mm/s, plan in mm (so plan / speed is seconds), all in double.
///   k_high: thrust_z 1 while jetting. ground = the stand's z on a final leg, else
///   spawnSurfaceHeight at the waypoint; h = feet z - ground; with vz the vertical speed and g =
///   k_gravity, t_fall = max(0, (vz + sqrt(vz^2 + 2 g h)) / g) when vz^2 + 2 g h > 0, else 0;
///   land = hspeed * t_fall. land >= plan: jet false and move_forward false. Else land >= plan *
///   k_high_coast_share_pct / 100: move_forward false (a jet then pushes straight up). Else no
///   change.
///   (5) Final zone (mode ignored). jet = the hysteresis state, forced on while feet z < stand z +
///   arrive_dz and energy > 0, and forced off while feet z > stand z + arrive_dz +
///   k_arrive_band_mm (arrive_dz: enemy_arrive_dz_mm on leg A, home_arrive_dz_mm on leg A+R+1);
///   thrust_z 1 while jetting. When the horizontal velocity's component to the left of the
///   feet-to-target line exceeds k_drift_threshold_mm_s, move_right is set; when it is below
///   -k_drift_threshold_mm_s, move_left is set (neither with the feet exactly over the stand).
///   Elsewhere both stay false.
///   (5b) Leg-0 hold. While state->leg == 0 and state->jump_pending, jet = false (the hysteresis
///   state of step 3 is kept). So a route whose leg 0 has a jump falls from the spawn without
///   jetting and jets only once the jump has started; a leg-0 jump never pends after the first
///   grounded call that meets step 7's gates. A jump on a later leg holds nothing.
///   (6) jet_held = jet; thrust_z = 0 when not jetting.
///   (7) Jump. A pending k_disc_45_behind jump starts when the runner is grounded, the feet are
///   less than k_disc_surface_mm above spawnSurfaceHeight at the feet, and shield * 100 >=
///   k_shield_max_hitpoints * k_disc_min_shield_pct: jump_pressed, flick_tick = 0, jump_pending
///   false. Otherwise it stays pending. The gate does not read flick_tick: a jump that becomes
///   pending while a flick runs (step 1 advancing mid-flick onto a leg with a jump) starts on the
///   first call that meets the gates, restarting the flick at tick 0.
///   (8) Flick. While flick_tick = k in [0, k_flick_ticks): view_yaw = yaw + k_flick_yaw_offsets[k]
///   (wrapping), view_pitch = k_flick_pitches[k]; move_forward, move_left, move_right and jet_held
///   false and thrust_z 0; fire_pressed and fire_held only on k == k_flick_fire_tick; aim_target
///   stays nullopt (the shot aims along the view); flick_tick becomes k + 1, or -1 after the last.
///   The flick ignores limits.max_yaw_step and does not change the carried yaw. So the jump call
///   is flick tick 0, and the fire comes k_flick_fire_tick calls after the jump.
///   No call outside a flick sets fire or aim_target. leg_ticks then counts this call.
[[nodiscard]] PlayerInputState followRoute(Route const& route, RouteStands const& stands,
                                           GameMap const& map, PlayerState const& agent,
                                           std::int32_t max_energy, FollowerState* state);

/// \brief Applies one tick's flag events to the follower: a k_grabbed whose agent is `agent_id`
///   sets carrying and moves to the first return leg (leg A+1, the own-stand leg when R == 0),
///   leg_ticks 0, without touching jump_pending or flick_tick (so the first return leg's own jump
///   does not fire). Other events change nothing.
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
///   hysteresis, and how many ticks it has stepped.
/// \detail Fields change only through stepRouteRun.
struct RouteRun {
    WorldState world;
    FollowerState follower;
    RouteStands stands;
    std::int32_t max_energy = 0;
    std::int32_t run_ticks = 0;
};

/// \brief The run of `route` on `map` before its first tick: the spawned body, airborne.
/// \pre routeShapeValid(route); routeStands(map, route.team) has a value.
/// \detail `world`: rules.constraint = freeHeading(), flags = initialFlags(map) without its zone
///   flags (isZoneFlag), so the world holds the map's team and MERC flags at home, and one agent:
///   makeSpawnState(map, spawn_x_mm, spawn_y_mm, Loadout{route.suit, route.weapons}, 0 ns) with
///   agent_id k_ego_agent_id and team_id route.team (feet k_spawn_height_above_ground_mm above
///   spawnSurfaceHeight at the spawn, velocity zero, not grounded; no spawn hold); every other
///   field default. `follower` = startFollower(route); `stands` = *routeStands(map, route.team);
///   `max_energy` = that agent's energy; run_ticks = 0. Spawn legality is not checked here
///   (callers check spawnPickAllowed). Pure.
[[nodiscard]] RouteRun startRouteRun(GameMap const& map, Route const& route);

/// \brief The runner (the agent with agent_id k_ego_agent_id) in `run.world`, or nullptr when its
///   body is gone. Pure.
[[nodiscard]] PlayerState const* routeRunner(RouteRun const& run);

/// \brief What one stepRouteRun applied and emitted.
/// \detail `input`: the runner's input of the tick. `events`: the tick's stepWorld events.
///   `leg`, `carrying`: the follower's leg and carrying after followRoute and before
///   noteFlagEvents.
struct RouteStepResult {
    PlayerInputState input;
    WorldStepEvents events;
    std::size_t leg = 0;
    bool carrying = false;
};

/// \brief Steps `run` by one tick.
/// \pre routeShapeValid(route); `run` came from startRouteRun(map, route) and changed only through
///   stepRouteRun with the same map and route; routeRunner(*run) != nullptr.
/// \detail input = followRoute(route, stands, map, *routeRunner(*run), max_energy, &follower);
///   leg and carrying read; world = stepWorld(world, {input}, map, nullptr, &events);
///   noteFlagEvents(route, events.flags, k_ego_agent_id, &follower); run_ticks + 1. Every call,
///   the first included, is such a tick (the first is the first tick after the spawn). The world
///   has the runner as its only agent, so the WorldInput has one entry. Deterministic: two runs
///   equal in every field, stepped with equal routes and maps, give results equal in the input's
///   controls (view_yaw, view_pitch, jet_held, thrust_z, ski_held, fire_held, move_forward,
///   move_left, move_right, whether aim_target is set) and intents (jump_pressed, fire_pressed),
///   leg, carrying and the counts of flag, fire and damage events, and next runs equal in
///   follower, run_ticks and world (tick; per agent agent_id, position, velocity, grounded,
///   energy, shield, armor and projectiles_spawned; the projectile count; per flag team_id,
///   stand, phase, position and holder).
[[nodiscard]] RouteStepResult stepRouteRun(GameMap const& map, Route const& route, RouteRun* run);

}  // namespace unbound::route
