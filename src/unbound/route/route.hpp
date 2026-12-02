/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/loadout.hpp"

// The data of a flag-run route: where one runner spawns, which loadout it carries, the legs it
// steers through, the stands it runs between and the score a rollout gives it. The follower and
// its run live in route_follow.hpp, the route file in route_file.hpp.

namespace unbound::route {

/// \brief Run ticks a rollout steps at most (120 s).
inline constexpr std::int32_t k_max_rollout_ticks = 12000;
/// \brief Idle ticks before the run, at most, until the spawned body is grounded.
inline constexpr std::int32_t k_settle_ticks = 100;
/// \brief Plan distance to a waypoint below which its leg may advance, mm.
inline constexpr std::int64_t k_leg_radius_mm = 30000;
/// \brief Plan distance to a stand within which a final leg climbs and brakes drift, mm.
inline constexpr std::int64_t k_final_zone_mm = 120000;
/// \brief Height band above the arrive height in which the final-leg jet is left to the
///   hysteresis; above it the jet is cut, mm.
inline constexpr std::int64_t k_arrive_band_mm = 1500;
/// \brief Sideways speed off the feet-to-target line above which a final leg strafes against it,
///   mm/s.
inline constexpr std::int64_t k_drift_threshold_mm_s = 800;
/// \brief A pending jump starts only while the feet are less than this above the surface, mm.
inline constexpr std::int64_t k_disc_surface_mm = 3000;
/// \brief A pending jump starts only at a shield of at least this percentage of the maximum.
inline constexpr std::int32_t k_disc_min_shield_pct = 60;
/// \brief Share of max energy a low leg keeps for a following high leg, percent.
inline constexpr std::int32_t k_high_leg_reserve_pct = 80;
/// \brief Smallest horizontal speed the low-leg reserve's time-to-go uses, mm/s.
inline constexpr std::int64_t k_reserve_min_hspeed_mm_s = 5000;
/// \brief Share of the plan distance to go at which a high leg's landing estimate releases
///   forward, percent.
inline constexpr std::int32_t k_high_coast_share_pct = 50;
/// \brief Plan distance to its waypoint within which an airborne high leg still advances, mm.
inline constexpr std::int64_t k_high_advance_radius_mm = 10000;
/// \brief Ticks of the flick disc jump, from its jump tick on.
inline constexpr std::int32_t k_flick_ticks = 5;
/// \brief The flick tick on which the disc fires (0 = the jump tick).
inline constexpr std::int32_t k_flick_fire_tick = 2;
/// \brief View yaw offset from the follower's yaw on each flick tick, yaw quanta (16384 = 90 deg).
inline constexpr std::array<std::uint16_t, k_flick_ticks> k_flick_yaw_offsets = {16384, 32768,
                                                                                 32768, 16384, 0};
/// \brief View pitch on each flick tick, pitch quanta (16384 = 90 deg, negative = down).
inline constexpr std::array<std::int16_t, k_flick_ticks> k_flick_pitches = {-4096, -8192, -8192,
                                                                            -4096, 0};
/// \brief Waypoints per phase (approach or return), at most.
inline constexpr std::size_t k_max_waypoints = 4;
/// \brief The route inventory: melee and the small disc launcher in position 1 (valid for every
///   suit).
inline constexpr std::array<weapon::WeaponType, k_inventory_slot_count> k_route_weapons = {
    weapon::WeaponType::k_sword, weapon::WeaponType::k_disc_launcher_s,
    weapon::WeaponType::k_none,  weapon::WeaponType::k_none,
    weapon::WeaponType::k_none,  weapon::WeaponType::k_none};

/// \brief A plan-view point a waypoint leg steers to, world mm.
struct RouteWaypoint {
    std::int64_t x_mm = 0;
    std::int64_t y_mm = 0;
    friend bool operator==(RouteWaypoint const&, RouteWaypoint const&) = default;
};

/// \brief How a leg uses its jet outside the final zone (see followRoute).
/// \detail k_default: jet forward and up by the energy hysteresis. k_low: jet forward only, and
///   keep a reserve when the next leg is k_high. k_high: jet forward and up until empty, then
///   release forward and cut the jet by the landing estimate so the runner comes down on the leg
///   target.
enum class LegMode : std::uint8_t { k_default, k_low, k_high };

/// \brief The jump a leg starts with (see followRoute).
/// \detail k_none: no jump. k_disc_45_behind: on the ground, jump and run the flick (fire the
///   disc looking back and 45 deg down, see k_flick_*).
enum class LegJump : std::uint8_t { k_none, k_disc_45_behind };

/// \brief One leg's jet hysteresis, mode and jump.
/// \detail Hysteresis: the jet turns on when energy rises above `jet_on_pct` % of the settled
///   body's energy and off when it falls below `jet_off_pct` % (k_high: off only at energy 0);
///   the state carries across legs. Valid: 0 <= jet_off_pct < jet_on_pct <= 100, mode and jump
///   named enumerators.
struct LegPolicy {
    std::int32_t jet_on_pct = 80;
    std::int32_t jet_off_pct = 30;
    LegMode mode = LegMode::k_default;
    LegJump jump = LegJump::k_none;
    friend bool operator==(LegPolicy const&, LegPolicy const&) = default;
};

/// \brief The human-executability limits the follower obeys.
/// \detail `max_yaw_step`: largest view-yaw change per tick, in yaw quanta (655 = 360 deg/s).
///   `min_leg_ticks`: a waypoint leg never advances before it has run this many ticks.
struct HumanLimits {
    std::int32_t max_yaw_step = 655;
    std::int32_t min_leg_ticks = 50;
    friend bool operator==(HumanLimits const&, HumanLimits const&) = default;
};

/// \brief One flag-run route: who runs it, where it spawns, and its legs.
/// \detail Legs: approach[0..A-1], the enemy stand (leg A), ret[0..R-1], the own stand (leg A+R+1);
///   `policies[i]` belongs to leg i, so a valid route has policies.size() == A + R + 2,
///   A, R <= k_max_waypoints, team in {1, 2}, validateLoadout(Loadout{suit, weapons}) and every
///   policy valid (LegPolicy). `map_name` is the .ubdmap stem (e.g. "katabatic_ta").
///   `enemy_arrive_dz_mm` / `home_arrive_dz_mm`: the feet height above the stand the final legs
///   climb to (see followRoute).
struct Route {
    std::string map_name;
    std::uint8_t team = 1;
    suit::SuitType suit = suit::SuitType::k_light;
    std::array<weapon::WeaponType, k_inventory_slot_count> weapons = k_route_weapons;
    std::int64_t spawn_x_mm = 0;
    std::int64_t spawn_y_mm = 0;
    std::vector<RouteWaypoint> approach;
    std::vector<RouteWaypoint> ret;
    std::vector<LegPolicy> policies;
    std::int32_t enemy_arrive_dz_mm = 0;
    std::int32_t home_arrive_dz_mm = 0;
    HumanLimits limits;
    friend bool operator==(Route const&, Route const&) = default;
};

/// \brief A flag stand's position, world mm.
struct StandPoint {
    std::int64_t x_mm = 0;
    std::int64_t y_mm = 0;
    std::int64_t z_mm = 0;
    friend bool operator==(StandPoint const&, StandPoint const&) = default;
};

/// \brief The two stands a route runs between: the runner's own and the enemy's.
struct RouteStands {
    StandPoint own;
    StandPoint enemy;
    friend bool operator==(RouteStands const&, RouteStands const&) = default;
};

/// \brief Whether `route` meets Route's validity rules that need no map: policies.size() ==
///   approach.size() + ret.size() + 2, approach and ret each at most k_max_waypoints long, team 1
///   or 2, validateLoadout(Loadout{suit, weapons}), and for every policy 0 <= jet_off_pct <
///   jet_on_pct <= 100, mode <= k_high and jump <= k_disc_45_behind (as integers). Pure.
[[nodiscard]] bool routeShapeValid(Route const& route);

/// \brief How a rollout ended: captured, ran out of ticks, stalled (see rollRoute) or lost its
/// body.
enum class RouteEnd : std::uint8_t { k_captured, k_timeout, k_stalled, k_lost_body };

/// \brief A rollout's outcome, integers only.
/// \detail `tier`: 5 captured within the armor budget, 4 captured over it, 3 grabbed and alive at
///   the end, 2 grabbed then body lost, 1 no grab and alive, 0 no grab and body lost.
///   `grab_tick` / `capture_tick`: the run tick of the event, -1 when none. `min_gap_enemy_mm`:
///   smallest gap to the enemy stand before the grab; `min_gap_home_mm`: smallest gap to the own
///   stand after the grab, -1 when no grab. Gap: hypot(max(0, horizontal distance - 1500),
///   max(0, |feet z - stand z| - 3000)) in mm, i.e. 0 inside the touch cylinder of
///   k_flag_grab_radius_mm and k_flag_grab_half_height_mm, rounded to whole mm.
///   `start_armor`: after the settle; `end_armor`: at the last sample (0 when the body was lost).
///   `max_hspeed_mm_s`: largest horizontal speed over the samples. `ticks`: run ticks stepped.
struct RouteScore {
    std::int32_t tier = 0;
    std::int32_t grab_tick = -1;
    std::int32_t capture_tick = -1;
    std::int64_t min_gap_enemy_mm = 0;
    std::int64_t min_gap_home_mm = -1;
    std::int32_t start_armor = 0;
    std::int32_t end_armor = 0;
    std::int64_t max_hspeed_mm_s = 0;
    RouteEnd end = RouteEnd::k_timeout;
    std::int32_t ticks = 0;
    friend bool operator==(RouteScore const&, RouteScore const&) = default;
};

}  // namespace unbound::route
