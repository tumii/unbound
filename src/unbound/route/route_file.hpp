/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <optional>
#include <string>
#include <string_view>

#include "src/unbound/route/route.hpp"

// The route file: a route (and optionally its score) as JSON, written by a search and read back
// by anything that replays or follows the route.

namespace unbound::route {

/// \brief `route` (and `score` when given) as pretty JSON. Keys:
///   "map" (string), "team" (int), "suit" (suit name), "weapons" (array of 6 weapon names, "none"
///   for k_none), "spawn_mm" ([x, y]), "spawn_yaw_deg" (int, degrees in [0, 360) of the yaw from
///   the spawn toward leg 0's target, rounded; written, ignored on read), "approach_mm" ([[x, y],
///   ...]), "return_mm" ([[x, y], ...]), "policies" ([{"jet_on_pct": int, "jet_off_pct": int,
///   "mode": "default" | "low" | "high", "jump": "none" | "disc_45_behind"}, ...]),
///   "enemy_arrive_dz_mm", "home_arrive_dz_mm" (int), "limits"
///   ({"max_yaw_step": int, "min_leg_ticks": int}), and when `score` is given "score" ({"tier",
///   "grab_tick", "capture_tick", "min_gap_enemy_mm", "min_gap_home_mm", "start_armor",
///   "end_armor", "max_hspeed_mm_s", "ticks": int; "end": "captured" | "timeout" | "stalled" |
///   "lost_body"}). Key order is not part of the contract. `stands` gives spawn_yaw_deg's leg-0
///   target when the route has no approach waypoint.
/// \pre The route's suit and weapons are valid enum values.
[[nodiscard]] std::string routeToJson(Route const& route, RouteStands const& stands,
                                      std::optional<RouteScore> const& score);

/// \brief A parsed route file: the route, the stored score when present, or an error.
struct RouteParse {
    std::optional<Route> route;
    std::optional<RouteScore> score;
    std::string error;
};

/// \brief Parses routeToJson's format. Unknown keys are ignored; "spawn_yaw_deg" is ignored.
/// \detail Error (route and score empty, `error` non-empty) on: invalid JSON or a top level that
///   is not an object, a missing required key (all but "score" and "spawn_yaw_deg"; "mode" and
///   "jump" are required per policy, so a policy with a "disc" key instead is an error), a wrong
///   type (including an integer outside its field's range and an unknown "end" string), an
///   unknown suit or weapon name, an unknown mode or jump name, a weapons array not of length 6, a
///   coordinate pair not of length 2, or a result that is not routeShapeValid.
///   parseRouteJson(routeToJson(r, s, sc)) gives back r and sc exactly.
[[nodiscard]] RouteParse parseRouteJson(std::string_view text);

}  // namespace unbound::route
