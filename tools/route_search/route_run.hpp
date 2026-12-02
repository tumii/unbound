/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/route/route.hpp"
#include "src/unbound/route/route_follow.hpp"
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
