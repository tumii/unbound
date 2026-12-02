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

// Following one route: the closed-loop follower that turns an agent's state into this tick's input,
// and the leg rules it steers by.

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

}  // namespace unbound::route
