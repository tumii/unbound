#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <variant>
#include <vector>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/platform/paths.hpp"
#include "src/unbound/shell/loadout_config.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/viewer_stage.hpp"
#include "tools/scene_viewer/scene_runner.hpp"
#include "tools/scene_viewer/scene_script.hpp"

// tools/scene_viewer/scene_trace: the sandbox-runnable half of scene_viewer -- everything
// scene_viewer.cpp does EXCEPT rendering: parses the same argv grammar, builds the scene through
// :scene_runner, steps it through the real stepWorld, and either writes the plain-text trace or
// checks two from-scratch runs agree, then exits. Never links render/*, SDL or net.

namespace {

using unbound::tools::SceneScript;

// Mirrors scene_viewer.cpp's own resolveMap: the viewers' stage (viewerStageMap) for an empty
// --map, the flat test-fixture plane for "flat", a ".fpsmap" path taken as-is, or a shipped
// map name resolved through resolveRuntimePath.
[[nodiscard]] unbound::GameMap resolveMap(SceneScript const& script) {
    if (script.map_name.empty()) return unbound::viewerStageMap();
    if (script.map_name == "flat") return unbound::flatFloor();
    constexpr std::string_view k_fpsmap_suffix = ".fpsmap";
    if (script.map_name.size() >= k_fpsmap_suffix.size() &&
        script.map_name.compare(script.map_name.size() - k_fpsmap_suffix.size(),
                                k_fpsmap_suffix.size(), k_fpsmap_suffix) == 0) {
        return unbound::loadMap(script.map_name);
    }
    std::string const path =
        unbound::platform::resolveRuntimePath("maps/" + script.map_name + ".fpsmap");
    return unbound::loadMap(path);
}

// Mirrors scene_viewer.cpp's own resolveConfigDir: UNBOUND_CONFIG_DIR when set and non-empty,
// else the game's own runtime configs/ directory.
[[nodiscard]] std::string resolveConfigDir() {
    if (char const* env_dir = std::getenv("UNBOUND_CONFIG_DIR");
        env_dir != nullptr && env_dir[0] != '\0') {
        return env_dir;
    }
    return unbound::platform::resolveRuntimePath("configs");
}

// True iff some agent (the ego or a scripted one) asks for a saved config loadout -- the gate
// for loading the real configs/ directory instead of a default-constructed GameConfig.
[[nodiscard]] bool anyAgentNeedsSavedConfig(SceneScript const& script) {
    for (unbound::tools::SceneAgentSpec const& agent : script.agents) {
        if (agent.loadout_index != 0) return true;
    }
    return false;
}

// Writes `trace` to stdout ("-") or to `path` (parent directories created first), returning
// false (with a stderr message) on a write failure.
[[nodiscard]] bool writeTrace(std::string const& path, std::string const& trace) {
    if (path == "-") {
        std::fwrite(trace.data(), 1, trace.size(), stdout);
        return true;
    }
    std::filesystem::path const fs_path(path);
    if (fs_path.has_parent_path()) {
        std::error_code error_code;
        std::filesystem::create_directories(fs_path.parent_path(), error_code);
    }
    std::ofstream file(path, std::ios::binary);
    if (!file) {
        std::fprintf(stderr, "scene_trace: cannot write '%s'\n", path.c_str());
        return false;
    }
    file.write(trace.data(), static_cast<std::streamsize>(trace.size()));
    return static_cast<bool>(file);
}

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
        map = resolveMap(script);
        unbound::app::installLoadoutChoices();
        if (anyAgentNeedsSavedConfig(script)) {
            config = unbound::loadGameConfigFromDomains(resolveConfigDir());
        }
    } catch (std::exception const& e) {
        std::fprintf(stderr, "scene_trace: %s\n", e.what());
        return 5;
    }

    std::int64_t const last_tick = unbound::tools::lastSceneTick(script);

    if (!script.trace_path.empty()) {
        unbound::tools::SceneSetup setup = unbound::tools::buildSceneSetup(script, map, config);
        unbound::WorldState world = std::move(setup.world);
        std::string trace;
        for (std::int64_t tick = 0; tick <= last_tick; ++tick) {
            unbound::tools::SceneTick stepped =
                unbound::tools::stepScene(script, world, setup.map, tick);
            world = std::move(stepped.world);
            unbound::tools::appendTrace(&trace, world, stepped.events);
        }
        if (!writeTrace(script.trace_path, trace)) return 5;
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
