/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/serve/route_view.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <optional>
#include <sstream>
#include <system_error>
#include <utility>

#include "src/unbound/route/route_file.hpp"
#include "src/unbound/route/route_follow.hpp"
#include "src/unbound/world/jet_clearance.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/world.hpp"

namespace unbound::serve {
namespace {

/// \brief `s` as a quoted JSON string; control characters are escaped as \\uXXXX.
std::string jsonString(std::string_view s) {
    std::string out = "\"";
    for (char const c : s) {
        if (c == '"' || c == '\\') {
            out += '\\';
            out += c;
        } else if (static_cast<unsigned char>(c) < 0x20) {
            char buf[8];
            std::snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned>(c));
            out += buf;
        } else {
            out += c;
        }
    }
    out += '"';
    return out;
}

/// \brief The route file's string for `end`.
std::string_view routeEndName(route::RouteEnd end) {
    switch (end) {
        case route::RouteEnd::k_captured:
            return "captured";
        case route::RouteEnd::k_timeout:
            return "timeout";
        case route::RouteEnd::k_stalled:
            return "stalled";
        case route::RouteEnd::k_lost_body:
            return "lost_body";
    }
    return "timeout";
}

/// \brief The JSON string for `end`.
std::string_view viewEndName(RouteViewEnd end) {
    switch (end) {
        case RouteViewEnd::k_captured:
            return "captured";
        case RouteViewEnd::k_lost_body:
            return "lost_body";
        case RouteViewEnd::k_timeout:
            return "timeout";
    }
    return "timeout";
}

/// \brief `tick` * 10 in ms, or -1 when `tick` is negative.
std::int64_t tickMs(std::int32_t tick) { return tick >= 0 ? std::int64_t{tick} * 10 : -1; }

/// \brief The waypoints as [[x, y], ...].
std::string waypointsJson(std::vector<route::RouteWaypoint> const& points) {
    std::ostringstream out;
    out << "[";
    for (std::size_t i = 0; i < points.size(); ++i) {
        if (i != 0) out << ",";
        out << "[" << points[i].x_mm << "," << points[i].y_mm << "]";
    }
    out << "]";
    return out.str();
}

/// \brief One listed file: its name, the parse outcome, and the sort keys of an ok entry.
struct ListedRoute {
    std::string file;
    std::string error;
    std::optional<route::Route> route;
    std::optional<route::RouteScore> score;
    std::int64_t return_ms = -1;
};

/// \brief The whole text of `path`, or nullopt when it cannot be read.
std::optional<std::string> readText(std::filesystem::path const& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return std::nullopt;
    std::ostringstream text;
    text << in.rdbuf();
    if (in.bad()) return std::nullopt;
    return text.str();
}

/// \brief Whether ok entry `a` lists before ok entry `b` (routeListingJson's order).
bool listsBefore(ListedRoute const& a, ListedRoute const& b) {
    if (a.route->map_name != b.route->map_name) return a.route->map_name < b.route->map_name;
    std::int32_t const a_tier = a.score ? a.score->tier : -1;
    std::int32_t const b_tier = b.score ? b.score->tier : -1;
    if (a_tier != b_tier) return a_tier > b_tier;
    if (a.return_ms != b.return_ms) {
        if (a.return_ms < 0) return false;
        if (b.return_ms < 0) return true;
        return a.return_ms < b.return_ms;
    }
    return a.file < b.file;
}

/// \brief The sample of the runner `agent` in `run` (agl measured on `map`).
RouteViewSample sampleOf(GameMap const& map, route::RouteRun const& run, PlayerState const& agent) {
    RouteViewSample s;
    s.t_ms = std::int64_t{run.run_ticks} * 10;
    s.x_mm = toMillimeters(agent.live.body.position.x);
    s.y_mm = toMillimeters(agent.live.body.position.y);
    s.z_mm = toMillimeters(agent.live.body.position.z);
    Vec3<double> const start{static_cast<double>(s.x_mm), static_cast<double>(s.y_mm),
                             static_cast<double>(s.z_mm)};
    ClearanceHit const hit = clearanceAlong(map, start, Vec3<double>{0.0, 0.0, -1.0},
                                            k_ground_ray_range_mm, k_ground_ray_step_mm, 0.0);
    s.agl_mm = hit.hit ? std::llround(hit.distance_mm) : -1;
    s.leg = static_cast<std::int32_t>(run.follower.leg);
    s.carrying = run.follower.carrying;
    return s;
}

}  // namespace

bool isRouteFileName(std::string_view name) {
    constexpr std::string_view k_suffix = ".json";
    if (name.size() <= k_suffix.size() || !name.ends_with(k_suffix)) return false;
    return name.find('/') == std::string_view::npos && name.find('\\') == std::string_view::npos &&
           name.find("..") == std::string_view::npos;
}

std::string routeListingJson(std::filesystem::path const& dir) {
    std::vector<ListedRoute> good;
    std::vector<ListedRoute> bad;
    std::error_code ec;
    for (std::filesystem::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code type_ec;
        if (!it->is_regular_file(type_ec)) continue;
        std::string const name = it->path().filename().string();
        if (!isRouteFileName(name)) continue;
        ListedRoute entry;
        entry.file = name;
        std::optional<std::string> const text = readText(it->path());
        if (!text) {
            entry.error = "cannot read";
            bad.push_back(std::move(entry));
            continue;
        }
        route::RouteParse parsed = route::parseRouteJson(*text);
        if (!parsed.route) {
            entry.error = parsed.error;
            bad.push_back(std::move(entry));
            continue;
        }
        entry.route = std::move(parsed.route);
        entry.score = parsed.score;
        if (entry.score && entry.score->grab_tick >= 0 && entry.score->capture_tick >= 0) {
            entry.return_ms =
                (std::int64_t{entry.score->capture_tick} - entry.score->grab_tick) * 10;
        }
        good.push_back(std::move(entry));
    }
    std::sort(good.begin(), good.end(), listsBefore);
    std::sort(bad.begin(), bad.end(),
              [](ListedRoute const& a, ListedRoute const& b) { return a.file < b.file; });

    std::ostringstream out;
    out << "{\"ok\":true,\"dir\":" << jsonString(dir.string()) << ",\"routes\":[";
    bool first = true;
    for (ListedRoute const& entry : good) {
        if (!first) out << ",";
        first = false;
        route::Route const& r = *entry.route;
        out << "{\"file\":" << jsonString(entry.file)
            << ",\"ok\":true,\"map\":" << jsonString(r.map_name) << ",\"team\":" << int{r.team}
            << ",\"suit\":" << jsonString(suit::name(r.suit)) << ",\"spawn_mm\":[" << r.spawn_x_mm
            << "," << r.spawn_y_mm << "],\"approach_mm\":" << waypointsJson(r.approach)
            << ",\"return_mm\":" << waypointsJson(r.ret) << ",\"legs\":" << r.policies.size()
            << ",\"score\":";
        if (entry.score) {
            route::RouteScore const& sc = *entry.score;
            out << "{\"tier\":" << sc.tier << ",\"grab_ms\":" << tickMs(sc.grab_tick)
                << ",\"capture_ms\":" << tickMs(sc.capture_tick)
                << ",\"return_ms\":" << entry.return_ms
                << ",\"end\":" << jsonString(routeEndName(sc.end)) << "}";
        } else {
            out << "null";
        }
        out << "}";
    }
    for (ListedRoute const& entry : bad) {
        if (!first) out << ",";
        first = false;
        out << "{\"file\":" << jsonString(entry.file)
            << ",\"ok\":false,\"error\":" << jsonString(entry.error) << "}";
    }
    out << "]}";
    return out.str();
}

std::string routeStandsJson(GameMap const& map) {
    std::optional<route::RouteStands> const stands = route::routeStands(map, 1);
    if (!stands) return "[]";
    std::ostringstream out;
    out << "[";
    for (auto const& [team, stand] : {std::pair{1, stands->own}, std::pair{2, stands->enemy}}) {
        if (team != 1) out << ",";
        out << "{\"team\":" << team << ",\"x_mm\":" << stand.x_mm << ",\"y_mm\":" << stand.y_mm
            << ",\"z_mm\":" << stand.z_mm << "}";
    }
    out << "]";
    return out.str();
}

RouteViewRun runRouteForView(GameMap const& map, route::Route const& route) {
    RouteViewRun result;
    route::RouteRun run = route::startRouteRun(map, route);
    for (;;) {
        PlayerState const* runner = route::routeRunner(run);
        if (runner == nullptr) {
            result.end = RouteViewEnd::k_lost_body;
            break;
        }
        if (run.run_ticks == route::k_max_rollout_ticks) {
            result.end = RouteViewEnd::k_timeout;
            break;
        }
        if (result.capture_tick >= 0 &&
            run.run_ticks - result.capture_tick - 1 == k_route_tail_ticks) {
            result.end = RouteViewEnd::k_captured;
            break;
        }
        if (run.run_ticks % k_route_sample_ticks == 0)
            result.samples.push_back(sampleOf(map, run, *runner));
        route::RouteStepResult const step = route::stepRouteRun(map, route, &run);
        for (FlagEvent const& event : step.events.flags) {
            if (event.agent != k_ego_agent_id) continue;
            if (event.kind == FlagEventKind::k_grabbed && result.grab_tick < 0)
                result.grab_tick = run.run_ticks - 1;
            if (event.kind == FlagEventKind::k_captured && result.capture_tick < 0)
                result.capture_tick = run.run_ticks - 1;
        }
    }
    PlayerState const* runner = route::routeRunner(run);
    if (runner != nullptr && run.run_ticks % k_route_sample_ticks != 0)
        result.samples.push_back(sampleOf(map, run, *runner));
    return result;
}

std::string routeRolloutJson(std::string_view file, RouteViewRun const& run) {
    std::ostringstream out;
    out << "{\"ok\":true,\"file\":" << jsonString(file)
        << ",\"end\":" << jsonString(viewEndName(run.end))
        << ",\"grab_ms\":" << tickMs(run.grab_tick)
        << ",\"capture_ms\":" << tickMs(run.capture_tick) << ",\"samples\":[";
    for (std::size_t i = 0; i < run.samples.size(); ++i) {
        RouteViewSample const& s = run.samples[i];
        if (i != 0) out << ",";
        out << "[" << s.t_ms << "," << s.x_mm << "," << s.y_mm << "," << s.z_mm << "," << s.agl_mm
            << "," << s.leg << "," << (s.carrying ? 1 : 0) << "]";
    }
    out << "]}";
    return out.str();
}

}  // namespace unbound::serve
