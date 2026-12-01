/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <cstdint>
#include <cstdio>
#include <exception>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/config/loadout_config.hpp"
#include "src/unbound/world/map_data.hpp"
#include "tools/scene_viewer/scene_digest.hpp"
#include "tools/scene_viewer/scene_map.hpp"
#include "tools/scene_viewer/scene_runner.hpp"
#include "tools/scene_viewer/scene_script.hpp"

// tools/scene_viewer/scene_trace: the sandbox-runnable half of scene_viewer -- everything
// scene_viewer.cpp does EXCEPT rendering: parses the same argv grammar, builds the scene through
// :scene_runner, steps it through the real stepWorld, and either writes the plain-text trace or
// checks two from-scratch runs agree, then exits. With `--digest` it also writes the outcome digest
// (scene_digest.hpp). Exit codes: 0 success; 2 bad argument; 4 the two runs diverged; 5 the map
// cannot be loaded, the config load failed or the trace or digest write failed.
// Never links render/*, SDL or net.

namespace {

using unbound::tools::SceneScript;

}  // namespace

int main(int argc, char** argv) {
    std::vector<std::string_view> args;
    args.reserve(static_cast<std::size_t>(argc > 0 ? argc - 1 : 0));
    for (int i = 1; i < argc; ++i) args.emplace_back(argv[i]);

    std::variant<SceneScript, std::string> parsed = unbound::tools::parseSceneArgs(args);
    if (std::holds_alternative<std::string>(parsed)) {
        std::fprintf(stderr, "scene_trace: %s\n", std::get<std::string>(parsed).c_str());
        return 2;
    }
    SceneScript const script = std::get<SceneScript>(parsed);

    unbound::GameMap map;
    unbound::GameConfig config;
    try {
        map = unbound::tools::resolveSceneMap(script.map_name);
        unbound::app::installLoadoutChoices();
        config = unbound::tools::loadSceneConfig(script);
    } catch (std::exception const& e) {
        std::fprintf(stderr, "scene_trace: %s\n", e.what());
        return 5;
    }

    std::int64_t const last_tick = unbound::tools::lastSceneTick(script);

    if (!script.trace_path.empty() || !script.digest_path.empty()) {
        unbound::tools::SceneSetup setup = unbound::tools::buildSceneSetup(script, map, config);
        unbound::WorldState world = std::move(setup.world);
        std::string trace;
        unbound::tools::SceneDigest digest;
        for (std::int64_t tick = 0; tick <= last_tick; ++tick) {
            unbound::tools::SceneTick stepped =
                unbound::tools::stepScene(script, world, setup.map, tick);
            unbound::tools::accumulateDigest(&digest, script, tick, world, stepped.world,
                                             stepped.events);
            world = std::move(stepped.world);
            unbound::tools::appendTrace(&trace, world, stepped.events);
        }
        if (!script.trace_path.empty() &&
            !unbound::tools::writeSceneTrace("scene_trace", script.trace_path, trace)) {
            return 5;
        }
        if (!script.digest_path.empty() &&
            !unbound::tools::writeSceneTrace("scene_trace", script.digest_path,
                                             unbound::tools::formatDigest(digest, script, world))) {
            return 5;
        }
    }

    if (script.verify_determinism) {
        std::optional<std::int64_t> const diverging_tick =
            unbound::tools::firstDivergingTick(script, map, config, last_tick);
        if (diverging_tick.has_value()) {
            std::fprintf(stderr, "scene_trace: runs diverge at tick %lld\n",
                         static_cast<long long>(*diverging_tick));
            return 4;
        }
    }

    return 0;
}
