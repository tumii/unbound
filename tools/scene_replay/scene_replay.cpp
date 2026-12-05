/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <cstdio>
#include <exception>
#include <filesystem>
#include <fstream>
#include <ios>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <variant>
#include <vector>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/config/loadout_config.hpp"
#include "src/unbound/route/route_file.hpp"
#include "src/unbound/world/map_data.hpp"
#include "tools/scene_replay/scene_replay_args.hpp"
#include "tools/scene_replay/scene_replay_run.hpp"
#include "tools/scene_viewer/scene_map.hpp"
#include "tools/scene_viewer/scene_runner.hpp"

// tools/scene_replay/scene_replay: a scene script (tools/scene_viewer's grammar plus --mode and
// --viewer) run through a GameHost under real match rules and written as a server replay to
// --out, which `./play --replay` plays. Exit codes: 0 success; 2 bad argument (a --route-agent file
// that cannot be read or parsed, or a route that does not fit the scene, included); 5 the map
// cannot be loaded, the config load failed, or the replay, trace or digest cannot be written; 6 the
// run failed (the match never went live, an agent could not be placed, or staging was refused).
// Stdout carries only a `--trace -` trace or a `--digest -` digest; the closing "scene_replay:
// wrote <out>" line and every error go to stderr.

namespace {

using unbound::tools::SceneReplayArgs;

}  // namespace

int main(int argc, char** argv) {
    std::vector<std::string_view> args;
    args.reserve(static_cast<std::size_t>(argc > 0 ? argc - 1 : 0));
    for (int i = 1; i < argc; ++i) args.emplace_back(argv[i]);

    std::variant<SceneReplayArgs, std::string> parsed = unbound::tools::parseSceneReplayArgs(args);
    if (std::holds_alternative<std::string>(parsed)) {
        std::fprintf(stderr, "scene_replay: %s\n", std::get<std::string>(parsed).c_str());
        return 2;
    }
    SceneReplayArgs replay_args = std::get<SceneReplayArgs>(parsed);
    std::filesystem::path const out = replay_args.script.out_dir;

    std::vector<unbound::tools::SceneRouteAgent> route_agents;
    for (unbound::tools::SceneRouteAgentArg const& arg : replay_args.options.route_agents) {
        std::string const prefix = "--route-agent " + std::to_string(arg.agent) + ": ";
        std::ifstream file(arg.file, std::ios::binary);
        std::ostringstream text;
        text << file.rdbuf();
        if (!file) {
            std::fprintf(stderr, "scene_replay: %scannot read '%s'\n", prefix.c_str(),
                         arg.file.c_str());
            return 2;
        }
        unbound::route::RouteParse const parse = unbound::route::parseRouteJson(text.str());
        if (!parse.route) {
            std::fprintf(stderr, "scene_replay: %s%s\n", prefix.c_str(), parse.error.c_str());
            return 2;
        }
        route_agents.push_back(unbound::tools::SceneRouteAgent{arg.agent, *parse.route});
    }

    unbound::GameMap map;
    unbound::GameConfig config;
    std::filesystem::path work_dir;
    try {
        map = unbound::tools::resolveSceneMap(replay_args.script.map_name);
        unbound::app::installLoadoutChoices();
        config = unbound::tools::loadSceneConfig(replay_args.script);
        work_dir = out.parent_path();
        if (work_dir.empty()) work_dir = ".";
        std::filesystem::create_directories(work_dir);
    } catch (std::exception const& e) {
        std::fprintf(stderr, "scene_replay: %s\n", e.what());
        return 5;
    }

    if (std::optional<std::string> const error = unbound::tools::applySceneRouteAgents(
            &replay_args.script, route_agents, map, replay_args.options.mode)) {
        std::fprintf(stderr, "scene_replay: %s\n", error->c_str());
        return 2;
    }

    unbound::tools::SceneReplayResult result;
    try {
        result = unbound::tools::runSceneReplay(replay_args, map, config, work_dir, route_agents);
    } catch (std::runtime_error const& e) {
        std::fprintf(stderr, "scene_replay: %s\n", e.what());
        return 6;
    }

    std::error_code ec;
    std::filesystem::rename(result.file, out, ec);
    if (ec) {
        std::fprintf(stderr, "scene_replay: cannot write %s: %s\n", out.string().c_str(),
                     ec.message().c_str());
        return 5;
    }

    if (!replay_args.script.trace_path.empty() &&
        !unbound::tools::writeSceneTrace("scene_replay", replay_args.script.trace_path,
                                         result.trace)) {
        return 5;
    }

    if (!replay_args.script.digest_path.empty() &&
        !unbound::tools::writeSceneTrace("scene_replay", replay_args.script.digest_path,
                                         result.digest)) {
        return 5;
    }

    std::fprintf(stderr, "scene_replay: wrote %s\n", out.string().c_str());
    return 0;
}
