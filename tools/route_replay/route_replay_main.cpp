/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <variant>
#include <vector>

#include "src/unbound/route/route.hpp"
#include "src/unbound/route/route_file.hpp"
#include "src/unbound/route/route_follow.hpp"
#include "src/unbound/rules/spawn_select.hpp"
#include "src/unbound/world/map_catalog.hpp"
#include "src/unbound/world/map_data.hpp"
#include "tools/route_replay/route_replay.hpp"

// tools/route_replay/route_replay: a route file run through the route stepper and written as a
// server replay to --out. Exit codes: 0 success, the result line on stdout; 2 bad argument; 1 an
// unreadable or invalid route file, a map that does not load, a map without two stands for the
// team, an illegal spawn, a recording that cannot be created, or a failed rename.

namespace {

using namespace unbound;
using namespace unbound::route_replay;

/// \brief `path` resolved against $BUILD_WORKING_DIRECTORY when set (bazel run), else as given.
std::filesystem::path resolvePath(std::string const& path) {
    std::filesystem::path const p{path};
    if (p.is_absolute()) return p;
    char const* base = std::getenv("BUILD_WORKING_DIRECTORY");
    return base != nullptr ? std::filesystem::path{base} / p : p;
}

/// \brief Runs the CLI; returns the exit code.
int run(int argc, char** argv) {
    std::vector<std::string_view> const raw(argv + 1, argv + argc);
    std::variant<RouteReplayArgs, std::string> const parsed = parseRouteReplayArgs(raw);
    if (auto const* err = std::get_if<std::string>(&parsed)) {
        std::cerr << "route_replay: " << *err << "\n";
        return 2;
    }
    RouteReplayArgs const& args = std::get<RouteReplayArgs>(parsed);

    std::ifstream in{resolvePath(args.route_file), std::ios::binary};
    if (!in) {
        std::cerr << "route_replay: cannot read " << args.route_file << "\n";
        return 1;
    }
    std::stringstream buffer;
    buffer << in.rdbuf();
    route::RouteParse const file = route::parseRouteJson(buffer.str());
    if (!file.route) {
        std::cerr << "route_replay: invalid route file " << args.route_file << ": " << file.error
                  << "\n";
        return 1;
    }
    route::Route const& route = *file.route;

    GameMap map;
    try {
        map = loadMap("maps/" + route.map_name + std::string(k_map_file_extension));
    } catch (std::exception const& e) {
        std::cerr << "route_replay: cannot load map '" << route.map_name << "': " << e.what()
                  << "\n";
        return 1;
    }
    if (!route::routeStands(map, route.team)) {
        std::cerr << "route_replay: map '" << route.map_name << "' has no two stands for team "
                  << int{route.team} << "\n";
        return 1;
    }
    if (!spawnPickAllowed(map, route.team, {}, static_cast<double>(route.spawn_x_mm),
                          static_cast<double>(route.spawn_y_mm), {}, 0.0)) {
        std::cerr << "route_replay: route spawn is not a legal spawn point\n";
        return 1;
    }

    std::filesystem::path const out = resolvePath(args.out_file);
    std::filesystem::path work_dir = out.parent_path();
    if (work_dir.empty()) work_dir = ".";
    RouteReplayResult result;
    try {
        std::filesystem::create_directories(work_dir);
        result = recordRouteReplay(map, route, args.tail_ms, work_dir);
    } catch (std::exception const& e) {
        std::cerr << "route_replay: cannot record: " << e.what() << "\n";
        return 1;
    }
    std::error_code ec;
    std::filesystem::rename(result.file, out, ec);
    if (ec) {
        std::cerr << "route_replay: cannot write " << out.string() << ": " << ec.message() << "\n";
        return 1;
    }
    std::cout << routeReplayLine(route, result, args.out_file) << "\n";
    return 0;
}

}  // namespace

int main(int argc, char** argv) { return run(argc, argv); }
