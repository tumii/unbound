/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/route/route.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"

// Running one route: the closed-loop follower that turns an agent's state into this tick's input,
// the rollout through the pure stepWorld that scores it, and the strict ranking of scores.

namespace unbound::route_search {

/// \brief The stall check's window, ticks.
inline constexpr std::int32_t k_stall_window_ticks = 1000;
/// \brief Plan motion over the stall window below which a rollout has stalled, mm.
inline constexpr std::int64_t k_stall_min_motion_mm = 2000;
/// \brief Armor a captured route may lose and stay in tier 5, percent of the settled armor.
inline constexpr std::int32_t k_default_armor_budget_pct = 50;

/// \brief The two stands a route of `team` runs between: own = the first stand of `team`, enemy =
///   the first stand of the other numbered team (3 - team), from initialFlags(map), mm.
/// \pre team in {1, 2}.
/// \detail Returns nullopt when either stand is missing (not a two-flag map). Pure.
[[nodiscard]] std::optional<route::RouteStands> routeStands(GameMap const& map, std::uint8_t team);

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
[[nodiscard]] FollowerState startFollower(route::Route const& route);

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
[[nodiscard]] PlayerInputState followRoute(route::Route const& route,
                                           route::RouteStands const& stands, GameMap const& map,
                                           PlayerState const& agent, std::int32_t max_energy,
                                           FollowerState* state);

/// \brief Applies one tick's flag events to the follower: a k_grabbed whose agent is `agent_id`
///   sets carrying and moves to the first return leg (leg A+1, the own-stand leg when R == 0),
///   leg_ticks 0, without touching disc_pending. Other events change nothing.
/// \pre `route` is the one `state` follows.
void noteFlagEvents(route::Route const& route, std::span<FlagEvent const> events,
                    std::uint64_t agent_id, FollowerState* state);

/// \brief Rollout settings. `armor_budget_pct` in [0, 100]; `keep_trace` fills
/// RolloutResult::trace.
struct RolloutOptions {
    std::int32_t armor_budget_pct = k_default_armor_budget_pct;
    bool keep_trace = false;
};

/// \brief One traced tick: the sample before the tick and the input applied in it.
/// \detail Row 0 is the settled state (tick 0, before the first run tick). Row k is the sample
///   before run tick k (tick = k), the follower's leg and carrying after its call for that tick,
///   and the input applied in it; a run with `ticks` = n has rows 0..n (row n: the final sample
///   with the follower's final leg and carrying, input fields all false/0), except k_lost_body,
///   which has rows 0..n-1 (no body after the last step), and a body lost in the settle, which
///   has no rows.
struct RouteTraceRow {
    std::int32_t tick = 0;
    std::int64_t x_mm = 0;
    std::int64_t y_mm = 0;
    std::int64_t z_mm = 0;
    std::int64_t vx_mm_s = 0;
    std::int64_t vy_mm_s = 0;
    std::int64_t vz_mm_s = 0;
    std::int32_t energy = 0;
    std::int32_t shield = 0;
    std::int32_t armor = 0;
    bool grounded = false;
    std::int32_t leg = 0;
    bool carrying = false;
    std::uint16_t view_yaw = 0;
    bool jet_held = false;
    bool ski_held = false;
    bool fire_pressed = false;
    bool jump_pressed = false;
    bool move_left = false;
    bool move_right = false;
    friend bool operator==(RouteTraceRow const&, RouteTraceRow const&) = default;
};

/// \brief A rollout's score and, when RolloutOptions::keep_trace, its trace (else empty).
struct RolloutResult {
    route::RouteScore score;
    std::vector<RouteTraceRow> trace;
    friend bool operator==(RolloutResult const&, RolloutResult const&) = default;
};

/// \brief Runs `route` on `map` with pure stepWorld and scores it.
/// \pre routeShapeValid(route); spawnPickAllowed(map, route.team, {}, spawn) holds;
/// routeStands(map,
///   route.team) has a value.
/// \detail World: one agent (makeSpawnState at the spawn, agent k_ego_agent_id, team
///   route.team, the route's loadout), flags = initialFlags(map), rules.constraint freeHeading().
///   Settle up to k_settle_ticks idle ticks (yaw toward leg 0's target) until grounded; a lost body
///   there gives tier 0, k_lost_body, ticks 0, armor 0 -> 0, min_gap_enemy_mm the spawned body's
///   gap. Then up to k_max_rollout_ticks run ticks of followRoute (max_energy = the spawned
///   body's energy) + stepWorld + noteFlagEvents. Before each run tick the sample is scored; the
///   stall check then runs. Ends: k_captured on the agent's k_captured event; k_lost_body when the
///   agent is gone after a step; k_stalled when, outside a final leg's k_final_zone_mm, the feet
///   moved less than k_stall_min_motion_mm in plan over the last k_stall_window_ticks ticks
///   (checked from tick k_stall_window_ticks on, before stepping); else k_timeout. Score per
///   RouteScore, where the enemy gap covers the samples up to the one before the grab's tick and
///   the home gap the samples from that one on. Tier 5 when captured and (start_armor -
///   end_armor) * 100 <= start_armor * armor_budget_pct, else 4. Deterministic: equal inputs give
///   equal results.
/// \todo ISSUE 26-12-01-13 Route search: stall end untested
[[nodiscard]] RolloutResult rollRoute(GameMap const& map, route::Route const& route,
                                      RolloutOptions const& options);

/// \brief Strict ranking of two scores: true when `a` ranks above `b`.
/// \detail Higher tier first. Tier 5: smaller capture_tick - grab_tick, then smaller
///   capture_tick, then smaller armor lost (start - end). Tier 4: smaller armor lost, then
///   smaller capture_tick - grab_tick, then smaller capture_tick. Tiers 2-3: smaller
///   min_gap_home_mm, then smaller grab_tick. Tiers 0-1: smaller min_gap_enemy_mm. False when
///   none of these differ (irreflexive, asymmetric, transitive).
[[nodiscard]] bool betterScore(route::RouteScore const& a, route::RouteScore const& b);

/// \brief A flat 2 km x 2 km course for tests: terrain at z 0, team 1's stand at (-400 m, 0, 0),
///   team 2's at (+400 m, 0, 0), one circle spawn zone of radius 50 m per team centred 100 m
///   behind its stand (outward along x), flag modes two_flag, region index built. Pure.
[[nodiscard]] GameMap flatFlagCourse();

}  // namespace unbound::route_search
