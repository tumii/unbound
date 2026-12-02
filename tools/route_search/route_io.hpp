/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>

#include "src/unbound/route/route.hpp"
#include "tools/route_search/route_run.hpp"
#include "unbound/common/suit/suit_type.hpp"

// Route files and the search CLI's text formats: the route JSON (written by a search, read back for
// a replay rollout), the per-tick trace TSV and the command line.

namespace unbound::route_search {

/// \brief `route` (and `score` when given) as pretty JSON. Keys:
///   "map" (string), "team" (int), "suit" (suit name), "weapons" (array of 6 weapon names, "none"
///   for k_none), "spawn_mm" ([x, y]), "spawn_yaw_deg" (int, degrees in [0, 360) of the yaw from
///   the spawn toward leg 0's target, rounded; written, ignored on read), "approach_mm" ([[x, y],
///   ...]), "return_mm" ([[x, y], ...]), "policies" ([{"jet_on_pct": int, "jet_off_pct": int,
///   "disc": bool}, ...]), "enemy_arrive_dz_mm", "home_arrive_dz_mm" (int), "limits"
///   ({"max_yaw_step": int, "min_leg_ticks": int}), and when `score` is given "score" ({"tier",
///   "grab_tick", "capture_tick", "min_gap_enemy_mm", "min_gap_home_mm", "start_armor",
///   "end_armor", "max_hspeed_mm_s", "ticks": int; "end": "captured" | "timeout" | "stalled" |
///   "lost_body"}). Key order is not part of the contract. `stands` gives spawn_yaw_deg's leg-0
///   target when the route has no approach waypoint.
/// \pre The route's suit and weapons are valid enum values.
[[nodiscard]] std::string routeToJson(route::Route const& route, route::RouteStands const& stands,
                                      std::optional<route::RouteScore> const& score);

/// \brief A parsed route file: the route, the stored score when present, or an error.
struct RouteParse {
    std::optional<route::Route> route;
    std::optional<route::RouteScore> score;
    std::string error;
};

/// \brief Parses routeToJson's format. Unknown keys are ignored; "spawn_yaw_deg" is ignored.
/// \detail Error (route and score empty, `error` non-empty) on: invalid JSON or a top level that
///   is not an object, a missing required key (all but "score" and "spawn_yaw_deg"), a wrong type
///   (including an integer outside its field's range and an unknown "end" string), an unknown suit
///   or weapon name, a weapons array not of length 6, a coordinate pair not of length 2, or a
///   result that is not routeShapeValid. parseRouteJson(routeToJson(r, s, sc)) gives back r and sc
///   exactly.
[[nodiscard]] RouteParse parseRouteJson(std::string_view text);

/// \brief The trace as TSV: a header line "tick\tx_mm\ty_mm\tz_mm\tvx_mm_s\tvy_mm_s\tvz_mm_s\t
///   energy\tshield\tarmor\tgrounded\tleg\tcarrying\tview_yaw\tjet\tski\tfire\tjump\tleft\tright",
///   then one line per row in that field order, integers, bools as 0/1, '\n' after every line.
[[nodiscard]] std::string routeTraceTsv(std::span<RouteTraceRow const> trace);

/// \brief The CLI's request.
struct RouteArgs {
    std::string map;
    std::uint8_t team = 1;
    suit::SuitType suit = suit::SuitType::k_light;
    std::int32_t jobs = 0;
    std::int32_t starts = 3;
    std::int32_t max_rollouts_per_start = 1000;
    std::int32_t armor_budget_pct = k_default_armor_budget_pct;
    std::optional<std::string> route_file;
    std::optional<std::string> out_file;
    std::optional<std::string> trace_file;
    friend bool operator==(RouteArgs const&, RouteArgs const&) = default;
};

/// \brief Parses the CLI (argv without the program name). Grammar:
///   --map <stem> (required) [--team 1|2] [--suit light|medium|heavy] [--jobs N>=1]
///   [--starts N>=1] [--max-rollouts-per-start N>=0] [--armor-budget-pct 0..100]
///   [--route FILE] [--out FILE] [--trace FILE]
/// \detail `jobs` 0 in the result means "not given" (the binary uses the clamped hardware
///   concurrency). Numbers are decimal int32, the whole value consumed. Errors (returned as the
///   string, exactly), checked in this order: per flag left to right "unknown flag '<f>'",
///   "missing value for <f>", "invalid value for <f>: '<v>'" (bad number, out of range, unknown
///   suit, team not 1 or 2); then "missing --map"; then "--route excludes --out" (a saved route is
///   only evaluated). Flags may repeat; the last wins.
[[nodiscard]] std::variant<RouteArgs, std::string> parseRouteArgs(
    std::span<std::string_view const> args);

}  // namespace unbound::route_search
