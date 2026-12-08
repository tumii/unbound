/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <thread>
#include <variant>
#include <vector>

#include "src/unbound/route/route.hpp"
#include "src/unbound/route/route_file.hpp"
#include "src/unbound/rules/spawn_select.hpp"
#include "src/unbound/world/map_catalog.hpp"
#include "src/unbound/world/map_data.hpp"
#include "tools/route_search/route_io.hpp"
#include "tools/route_search/route_run.hpp"
#include "tools/route_search/route_search.hpp"
#include "tools/route_search/route_site.hpp"
#include "unbound/common/suit/suits.hpp"

namespace {

using namespace unbound;
using namespace unbound::route_search;
using namespace unbound::route;

/// \brief `path` resolved against $BUILD_WORKING_DIRECTORY when set (bazel run), else as given.
std::filesystem::path resolvePath(std::string const& path) {
    std::filesystem::path const p{path};
    if (p.is_absolute()) return p;
    char const* base = std::getenv("BUILD_WORKING_DIRECTORY");
    return base != nullptr ? std::filesystem::path{base} / p : p;
}

/// \brief Writes `text` to `path`, creating missing parent directories; false when the open, the
///   write or the close fails.
bool writeFile(std::string const& path, std::string const& text) {
    std::filesystem::path const p = resolvePath(path);
    std::error_code ec;
    if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path(), ec);
    std::ofstream out{p, std::ios::binary};
    out << text;
    out.close();
    return static_cast<bool>(out);
}

/// \brief Writes `text` to `path`.tmp and renames it onto `path` (resolved, parent directories
///   created), so `path` always holds a whole file; false on failure, after removing `path`.tmp.
bool writeFileAtomic(std::string const& path, std::string const& text) {
    std::filesystem::path const p = resolvePath(path);
    std::filesystem::path tmp = p;
    tmp += ".tmp";
    std::error_code ec;
    if (writeFile(tmp.string(), text)) {
        std::filesystem::rename(tmp, p, ec);
        if (!ec) return true;
    }
    std::filesystem::remove(tmp, ec);
    return false;
}

/// \brief The return time of `s` in ms, -1 without a capture.
long long returnMs(RouteScore const& s) {
    return s.capture_tick >= 0 ? (static_cast<long long>(s.capture_tick) - s.grab_tick) * 10 : -1;
}

/// \brief The file at `path` (resolved), or nullopt when unreadable.
std::optional<std::string> readFile(std::string const& path) {
    std::ifstream in{resolvePath(path), std::ios::binary};
    if (!in) return std::nullopt;
    std::stringstream buffer;
    buffer << in.rdbuf();
    return buffer.str();
}

/// \brief The route file token of `end`.
char const* endToken(RouteEnd end) {
    switch (end) {
        case RouteEnd::k_captured:
            return "captured";
        case RouteEnd::k_timeout:
            return "timeout";
        case RouteEnd::k_stalled:
            return "stalled";
        case RouteEnd::k_lost_body:
            return "lost_body";
    }
    return "timeout";
}

/// \brief The CLI name of `family`.
char const* familyName(SeedFamily family) {
    switch (family) {
        case SeedFamily::k_plain:
            return "plain";
        case SeedFamily::k_modes:
            return "modes";
        case SeedFamily::k_site:
            return "site";
    }
    return "plain";
}

/// \brief Prints the result line on stdout.
void printLine(Route const& route, RouteScore const& s, std::int64_t rollouts) {
    auto const ms = [](std::int64_t ticks) { return ticks < 0 ? std::int64_t{-1} : ticks * 10; };
    std::int64_t const ret =
        s.capture_tick >= 0 ? ms(static_cast<std::int64_t>(s.capture_tick) - s.grab_tick) : -1;
    std::printf(
        "route map=%s team=%d suit=%s tier=%d end=%s grab_ms=%lld capture_ms=%lld return_ms=%lld "
        "armor=%d->%d max_speed_mm_s=%lld rollouts=%lld\n",
        route.map_name.c_str(), static_cast<int>(route.team),
        std::string{suit::name(route.suit)}.c_str(), s.tier, endToken(s.end),
        static_cast<long long>(ms(s.grab_tick)), static_cast<long long>(ms(s.capture_tick)),
        static_cast<long long>(ret), s.start_armor, s.end_armor,
        static_cast<long long>(s.max_hspeed_mm_s), static_cast<long long>(rollouts));
}

/// \brief Runs the CLI; returns the exit code.
int run(int argc, char** argv) {
    std::vector<std::string_view> const raw(argv + 1, argv + argc);
    std::variant<RouteArgs, std::string> const parsed = parseRouteArgs(raw);
    if (auto const* err = std::get_if<std::string>(&parsed)) {
        std::cerr << "route_search: " << *err << "\n";
        return 2;
    }
    RouteArgs const& args = std::get<RouteArgs>(parsed);

    GameMap map;
    try {
        map = loadMap("maps/" + args.map + std::string(k_map_file_extension));
    } catch (std::exception const& e) {
        std::cerr << "route_search: cannot load map '" << args.map << "': " << e.what() << "\n";
        return 1;
    }
    std::optional<RouteStands> const stands = routeStands(map, args.team);
    if (!stands) {
        std::cerr << "route_search: map '" << args.map << "' has no two stands for team "
                  << int{args.team} << "\n";
        return 1;
    }
    buildRegionIndex(&map);
    if (args.survey) {
        for (std::string const& line : surveyLines(map, args.map, args.team, args.suit))
            std::cout << line << "\n";
        return 0;
    }
    RolloutOptions rollout;
    rollout.armor_budget_pct = args.armor_budget_pct;
    auto const started = std::chrono::steady_clock::now();
    auto const elapsed = [&] {
        return std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
    };

    Route route;
    RouteScore score;
    std::int64_t rollouts = 1;
    if (args.route_file) {
        std::optional<std::string> const text = readFile(*args.route_file);
        if (!text) {
            std::cerr << "route_search: cannot read " << *args.route_file << "\n";
            return 1;
        }
        RouteParse const file = parseRouteJson(*text);
        if (!file.route) {
            std::cerr << "route_search: invalid route file " << *args.route_file << ": "
                      << file.error << "\n";
            return 1;
        }
        route = *file.route;
        if (!spawnPickAllowed(map, route.team, {}, static_cast<double>(route.spawn_x_mm),
                              static_cast<double>(route.spawn_y_mm), {}, 0.0)) {
            std::cerr << "route_search: route spawn is not a legal spawn point\n";
            return 1;
        }
    } else {
        bool const any_grid = std::ranges::any_of(args.spawn_grids, [&](SpawnGrid g) {
            return !legalSpawnGrid(map, args.team, g).empty();
        });
        if (!any_grid) {
            std::cerr << "route_search: no legal spawn point for team " << int{args.team} << "\n";
            return 1;
        }
        SearchOptions options;
        options.team = args.team;
        options.suit = args.suit;
        unsigned const hw = std::thread::hardware_concurrency();
        options.jobs = args.jobs > 0 ? args.jobs : std::clamp(static_cast<std::int32_t>(hw), 1, 16);
        options.starts = args.starts;
        options.max_rollouts_per_start = args.max_rollouts_per_start;
        options.rollout = rollout;
        options.depth_bases = args.depth_bases;
        options.on_start_done = [&args](StartProgress const& p) {
            std::cerr << "route_search: ";
            // ISSUE 26-12-03-05 Route search: the depth progress line overstates the base count
            if (p.base > 0) std::cerr << "depth base " << p.base << "/" << args.depth_bases << " ";
            std::cerr << "start " << p.index << "/" << p.starts << " seeds " << familyName(p.family)
                      << " grid " << (p.grid == SpawnGrid::k_high ? "high" : "even") << " tier "
                      << p.score.tier << " return_ms " << returnMs(p.score) << "; best tier "
                      << p.best.tier << " return_ms " << returnMs(p.best) << "\n";
        };
        if (args.out_file) {
            options.on_improve = [&](SearchResult const& best) {
                if (!writeFileAtomic(*args.out_file, routeToJson(best.route, *stands, best.score)))
                    std::cerr << "route_search: cannot write checkpoint " << *args.out_file << "\n";
            };
        }
        SearchResult const result =
            searchRouteVariants(map, args.map, options, args.seed_families, args.spawn_grids);
        std::cerr << "route_search: seeds " << familyName(result.family) << " grid "
                  << (result.grid == SpawnGrid::k_high ? "high" : "even") << " won; depth base "
                  << result.depth_base << "; seed tiers";
        for (std::size_t t = 0; t < result.seed_tiers.size(); ++t)
            std::cerr << " t" << t << "=" << result.seed_tiers[t];
        std::cerr << "; best seed tier " << result.best_seed_score.tier << " return_ticks "
                  << (result.best_seed_score.capture_tick >= 0
                          ? result.best_seed_score.capture_tick - result.best_seed_score.grab_tick
                          : -1)
                  << "; jobs " << options.jobs << "; " << elapsed() << " s\n";
        if (result.rollouts == 0) {
            std::cerr << "route_search: no seed for team " << int{args.team} << "\n";
            return 1;
        }
        route = result.route;
        score = result.score;
        rollouts = result.rollouts;
        if (args.out_file && !writeFileAtomic(*args.out_file, routeToJson(route, *stands, score))) {
            std::cerr << "route_search: cannot write " << *args.out_file << "\n";
            return 1;
        }
    }

    if (args.route_file || args.trace_file) {
        RolloutOptions traced = rollout;
        traced.keep_trace = args.trace_file.has_value();
        RolloutResult const replay = rollRoute(map, route, traced);
        if (args.route_file) score = replay.score;
        if (args.trace_file && !writeFile(*args.trace_file, routeTraceTsv(replay.trace))) {
            std::cerr << "route_search: cannot write " << *args.trace_file << "\n";
            return 1;
        }
    }
    printLine(route, score, rollouts);
    std::cerr << "route_search: done in " << elapsed() << " s\n";
    return 0;
}

}  // namespace

int main(int argc, char** argv) { return run(argc, argv); }
