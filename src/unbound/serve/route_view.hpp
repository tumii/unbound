/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "src/unbound/route/route.hpp"
#include "src/unbound/world/map_data.hpp"

// The configure page's routes tab: the listing of route files, a map's stands and a route's
// rollout, each as the JSON text the panel serves.

namespace unbound::serve {

/// \brief Run ticks between two rollout samples.
inline constexpr std::int32_t k_route_sample_ticks = 10;
/// \brief Run ticks a rollout keeps stepping after the capture.
inline constexpr std::int32_t k_route_tail_ticks = 200;
/// \brief Step of the downward ray that measures height over ground, mm.
inline constexpr double k_ground_ray_step_mm = 250.0;
/// \brief Range of the downward ray that measures height over ground, mm.
inline constexpr double k_ground_ray_range_mm = 500000.0;

/// \brief Whether `name` may be served as a route file name: at least one character followed by
///   ".json", and no '/', '\\' or ".." anywhere in it. Pure.
[[nodiscard]] bool isRouteFileName(std::string_view name);

/// \brief GET /routes for `dir`.
/// \detail JSON {"ok":true,"dir":"<dir>","routes":[...]}. One entry per regular file in `dir`
///   whose name passes isRouteFileName (other files are ignored; no subdirectories). A file that
///   reads and parses (route::parseRouteJson) gives {"file","ok":true,"map","team","suit",
///   "spawn_mm":[x,y],"approach_mm":[[x,y],...],"return_mm":[[x,y],...],"legs":<policies.size()>,
///   "score":null | {"tier","grab_ms","capture_ms","return_ms","end"}}, where grab_ms =
///   grab_tick * 10 and capture_ms = capture_tick * 10 (-1 when the tick is -1), return_ms =
///   (capture_tick - grab_tick) * 10 when both are >= 0, else -1, and end is the route file's end
///   string ("captured", "timeout", "stalled" or "lost_body"). "suit" is the suit name as the
///   route file writes it. A file that cannot be read or does not parse gives {"file","ok":false,
///   "error":"<parseRouteJson error or 'cannot read'>"}. Order: ok entries by map ascending, then
///   tier descending (no score last), then return_ms ascending (-1 last), then file ascending;
///   then bad entries by file ascending. A missing or empty `dir` lists nothing ("routes":[]).
///   Reads the files on every call.
[[nodiscard]] std::string routeListingJson(std::filesystem::path const& dir);

/// \brief The stands of `map` as a JSON array fragment for POST /route_map:
///   [{"team":1,"x_mm","y_mm","z_mm"},{"team":2,...}] from route::routeStands(map, 1) (own =
///   team 1, enemy = team 2), or [] when routeStands gives nullopt. Pure.
[[nodiscard]] std::string routeStandsJson(GameMap const& map);

/// \brief How a view rollout ended: captured (and its tail stepped), body lost, or the run cap.
enum class RouteViewEnd : std::uint8_t { k_captured, k_lost_body, k_timeout };

/// \brief One rollout sample: the runner before run tick t_ms / 10.
/// \detail x/y/z: the runner's body position (the point the route follower treats as the feet),
///   mm. agl_mm: height over ground, the distance of clearanceAlong(map, position, (0, 0, -1),
///   k_ground_ray_range_mm, k_ground_ray_step_mm, 0) when it hits (0 when the position itself is
///   solid), else -1; rounded to mm. leg, carrying: the follower's after the previous tick (leg 0,
///   false at t_ms 0).
struct RouteViewSample {
    std::int64_t t_ms = 0;
    std::int64_t x_mm = 0;
    std::int64_t y_mm = 0;
    std::int64_t z_mm = 0;
    std::int64_t agl_mm = 0;
    std::int32_t leg = 0;
    bool carrying = false;
    friend bool operator==(RouteViewSample const&, RouteViewSample const&) = default;
};

/// \brief A view rollout: how it ended, the grab and capture run ticks (-1 when none), and the
///   samples.
struct RouteViewRun {
    RouteViewEnd end = RouteViewEnd::k_timeout;
    std::int32_t grab_tick = -1;
    std::int32_t capture_tick = -1;
    std::vector<RouteViewSample> samples;
    friend bool operator==(RouteViewRun const&, RouteViewRun const&) = default;
};

/// \brief Rolls `route` out on `map` with route::startRouteRun / route::stepRouteRun.
/// \pre routeShapeValid(route); routeStands(map, route.team) has a value; buildRegionIndex has
///   run on `map`.
/// \detail Before each step, in this order: when the runner is gone, end k_lost_body; when
///   run_ticks == k_max_rollout_ticks, k_timeout; when a capture happened and run_ticks -
///   capture_tick - 1 == k_route_tail_ticks, k_captured. Otherwise a sample is taken when
///   run_ticks % k_route_sample_ticks == 0, then one stepRouteRun. The first k_grabbed and
///   k_captured flag events of agent k_ego_agent_id set grab_tick and capture_tick to run_ticks
///   - 1 after their step. At the end, the final state is sampled too when the runner is present
///   and run_ticks % k_route_sample_ticks != 0. So samples are in strictly increasing t_ms,
///   start at t_ms 0 with the spawned body, and are k_route_sample_ticks * 10 ms apart except
///   the last. No stall end. grab_tick and capture_tick equal route_replay's for the same route.
///   Deterministic: equal inputs give equal results. Spawn legality is the caller's.
[[nodiscard]] RouteViewRun runRouteForView(GameMap const& map, route::Route const& route);

/// \brief POST /route_rollout's success JSON for route file `file`:
///   {"ok":true,"file":"<file>","end":"captured"|"lost_body"|"timeout","grab_ms","capture_ms",
///   "samples":[[t_ms,x_mm,y_mm,z_mm,agl_mm,leg,carrying(0|1)],...]}, ms = tick * 10 or -1. Pure.
[[nodiscard]] std::string routeRolloutJson(std::string_view file, RouteViewRun const& run);

}  // namespace unbound::serve
