/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <cstdint>
#include <cstdio>
#include <exception>
#include <fstream>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/config/loadout_config.hpp"
#include "src/unbound/world/map_data.hpp"
#include "tools/scene_viewer/scene_digest.hpp"
#include "tools/scene_viewer/scene_expect.hpp"
#include "tools/scene_viewer/scene_map.hpp"
#include "tools/scene_viewer/scene_runner.hpp"
#include "tools/scene_viewer/scene_script.hpp"

// tools/scene_viewer/scene_trace: the sandbox-runnable half of scene_viewer -- everything
// scene_viewer.cpp does EXCEPT rendering: parses the same argv grammar, builds the scene through
// :scene_runner, steps it through the real stepWorld, and either writes the plain-text trace or
// checks two from-scratch runs agree, then exits. With `--digest` it also writes the outcome digest
// (scene_digest.hpp).
// Its own flags, split off argv before the scene grammar (scene_viewer refuses them, exit 2):
// `--expect <path>` reads the file at `path` (relative to the working directory) and checks its
// applicable `# expect` lines (scene_expect.hpp) on this run's trace; `--expect-tag <tag>` selects
// the lines tagged `<tag>` as well as the untagged ones. With `--expect` the scene is stepped and
// traced even without `--trace` or `--digest`. An unreadable file prints `scene_trace: cannot read
// '<path>'`, a parse error `scene_trace: <path>:<line>: <message>` (or `scene_trace: <path>:
// <message>` for a whole-file error), both before the map loads. After the run, one
// formatExpectResult line per applicable expectation goes to stderr in file order, before the
// determinism check; stdout stays free for `--trace -` and `--digest -`.
// Exit codes: 0 success; 2 bad argument, unreadable or unparsable expectation file, or an
// expectation ERROR; 4 the two runs diverged; 5 the map cannot be loaded, the config load failed or
// the trace or digest write failed; 6 an expectation failed. When several apply: argv and file
// errors (2) first, then 5, then 4, then an expectation ERROR (2), then 6.
// Never links render/*, SDL or net.

namespace {

using unbound::tools::SceneScript;

/// \brief The whole content of the file at `path`, or nullopt when it cannot be opened or read.
[[nodiscard]] std::optional<std::string> readFile(std::string const& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return std::nullopt;
    std::ostringstream content;
    content << in.rdbuf();
    if (in.bad()) return std::nullopt;
    return content.str();
}

}  // namespace

int main(int argc, char** argv) {
    std::vector<std::string_view> args;
    args.reserve(static_cast<std::size_t>(argc > 0 ? argc - 1 : 0));
    for (int i = 1; i < argc; ++i) args.emplace_back(argv[i]);

    std::variant<unbound::tools::ExpectArgs, std::string> split =
        unbound::tools::splitExpectArgs(args);
    if (std::holds_alternative<std::string>(split)) {
        std::fprintf(stderr, "scene_trace: %s\n", std::get<std::string>(split).c_str());
        return 2;
    }
    unbound::tools::ExpectArgs const expect = std::get<unbound::tools::ExpectArgs>(split);

    std::variant<SceneScript, std::string> parsed = unbound::tools::parseSceneArgs(expect.rest);
    if (std::holds_alternative<std::string>(parsed)) {
        std::fprintf(stderr, "scene_trace: %s\n", std::get<std::string>(parsed).c_str());
        return 2;
    }
    SceneScript const script = std::get<SceneScript>(parsed);

    std::optional<unbound::tools::ExpectationSet> expectations;
    if (!expect.path.empty()) {
        std::optional<std::string> const text = readFile(expect.path);
        if (!text.has_value()) {
            std::fprintf(stderr, "scene_trace: cannot read '%s'\n", expect.path.c_str());
            return 2;
        }
        std::variant<unbound::tools::ExpectationSet, unbound::tools::ExpectParseError> parsed_set =
            unbound::tools::parseExpectations(*text, expect.tag);
        if (auto const* error = std::get_if<unbound::tools::ExpectParseError>(&parsed_set)) {
            if (error->line == 0) {
                std::fprintf(stderr, "scene_trace: %s: %s\n", expect.path.c_str(),
                             error->message.c_str());
            } else {
                std::fprintf(stderr, "scene_trace: %s:%d: %s\n", expect.path.c_str(), error->line,
                             error->message.c_str());
            }
            return 2;
        }
        expectations = std::get<unbound::tools::ExpectationSet>(std::move(parsed_set));
    }

    unbound::GameMap map;
    unbound::GameConfig config;
    try {
        map = unbound::tools::resolveSceneMap(script.map_name);
        unbound::installLoadoutChoices();
        config = unbound::tools::loadSceneConfig(script);
    } catch (std::exception const& e) {
        std::fprintf(stderr, "scene_trace: %s\n", e.what());
        return 5;
    }

    std::int64_t const last_tick = unbound::tools::lastSceneTick(script);

    std::vector<unbound::tools::ExpectResult> results;
    if (!script.trace_path.empty() || !script.digest_path.empty() || expectations.has_value()) {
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
        if (expectations.has_value()) {
            results = unbound::tools::evaluateExpectations(*expectations, trace);
            for (unbound::tools::ExpectResult const& result : results) {
                std::fprintf(stderr, "%s\n",
                             unbound::tools::formatExpectResult(expect.path, result).c_str());
            }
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

    bool failed = false;
    for (unbound::tools::ExpectResult const& result : results) {
        if (result.verdict == unbound::tools::ExpectVerdict::k_error) return 2;
        failed = failed || result.verdict == unbound::tools::ExpectVerdict::k_fail;
    }
    return failed ? 6 : 0;
}
