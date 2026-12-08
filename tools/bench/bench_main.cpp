/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/config/loadout_config.hpp"
#include "src/unbound/platform/paths.hpp"
#include "src/unbound/replay/replay_codec.hpp"
#include "src/unbound/world/map_catalog.hpp"
#include "src/unbound/world/map_data.hpp"
#include "tools/bench/bench_args.hpp"
#include "tools/bench/bench_runner.hpp"
#include "tools/scene_viewer/scene_map.hpp"
#include "tools/scene_viewer/scene_script.hpp"
#include "unbound/profile/capture_json.hpp"
#include "unbound/profile/summary.hpp"

// tools/bench/bench: the headless, deterministic bench. Runs a scene script or a recorded replay
// through the sim and the client's per-tick CPU work and writes DIR/trace.json and
// DIR/summary.json (threads "sim", "main", "knowledge" and "overlays", summary source = the
// label). Exit 0 on
// success, 2 on a bad argument, 5 when the map, config or replay cannot be loaded or decoded, 6
// when writing fails.

namespace {

constexpr int k_exit_bad_argument = 2;
constexpr int k_exit_load_failed = 5;
constexpr int k_exit_write_failed = 6;
constexpr std::size_t k_printed_scopes = 5;

/// \brief UNBOUND_CONFIG_DIR when set and non-empty, else the runtime configs/ directory.
std::string resolveConfigDir() {
    if (char const* env_dir = std::getenv("UNBOUND_CONFIG_DIR");
        env_dir != nullptr && env_dir[0] != '\0') {
        return env_dir;
    }
    return unbound::platform::resolveRuntimePath("configs");
}

/// \brief The whole file at `path`; throws std::runtime_error when it cannot be read.
std::vector<std::byte> readFile(std::string const& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("cannot read '" + path + "'");
    std::vector<char> const chars{std::istreambuf_iterator<char>(file),
                                  std::istreambuf_iterator<char>()};
    std::vector<std::byte> bytes(chars.size());
    std::transform(chars.begin(), chars.end(), bytes.begin(),
                   [](char c) { return static_cast<std::byte>(c); });
    return bytes;
}

/// \brief Seconds as whole ns.
unbound::NanosecondI64 secondsToNs(double seconds) {
    return static_cast<std::int64_t>(std::llround(seconds * 1e9)) * unbound::ns;
}

/// \brief One line per thread plus its top scopes by share, then the agent counts.
void printResult(unbound::bench::BenchResult const& result) {
    for (unbound::profile::ThreadCapture const& capture : result.threads) {
        unbound::profile::ThreadSummary const summary =
            unbound::profile::summarize(capture.thread_name, capture.frames, capture.budget_ns);
        std::printf(
            "%s: frames %lld, mean %.3f ms, p99 %.3f ms, max %.3f ms, slow %lld, over budget "
            "%lld\n",
            summary.thread_name.c_str(), static_cast<long long>(summary.frames),
            summary.frame.mean_us / 1000.0, summary.frame.p99_us / 1000.0,
            summary.frame.max_us / 1000.0, static_cast<long long>(summary.slow_frames),
            static_cast<long long>(summary.over_budget));
        std::vector<unbound::profile::ScopeSummary> scopes = summary.scopes;
        std::ranges::stable_sort(scopes,
                                 [](auto const& a, auto const& b) { return a.share > b.share; });
        for (std::size_t i = 0; i < std::min(k_printed_scopes, scopes.size()); ++i) {
            std::printf("  %-24s share %5.1f %%, mean %.3f ms, p99 %.3f ms\n",
                        scopes[i].name.c_str(), scopes[i].share * 100.0,
                        scopes[i].per_frame.mean_us / 1000.0, scopes[i].per_frame.p99_us / 1000.0);
        }
    }
    std::printf("agents first=%zu last=%zu ticks=%lld\n", result.agents_first, result.agents_last,
                static_cast<long long>(result.ticks));
}

}  // namespace

int main(int argc, char** argv) {
    std::vector<std::string_view> args;
    for (int i = 1; i < argc; ++i) args.emplace_back(argv[i]);
    std::variant<unbound::bench::BenchArgs, std::string> parsed =
        unbound::bench::parseBenchArgs(args);
    if (std::holds_alternative<std::string>(parsed)) {
        std::fprintf(stderr, "bench: %s\n", std::get<std::string>(parsed).c_str());
        return k_exit_bad_argument;
    }
    unbound::bench::BenchArgs const bench_args = std::get<unbound::bench::BenchArgs>(parsed);

    unbound::bench::DebrisBenchOptions const debris{bench_args.debris, bench_args.debris_vanish_ms};
    unbound::bench::BenchResult result;
    if (bench_args.scene) {
        std::vector<std::string> scene_args = bench_args.scene_args;
        scene_args.emplace_back("--out");
        scene_args.push_back(bench_args.out_dir);
        std::vector<std::string_view> const scene_views(scene_args.begin(), scene_args.end());
        std::variant<unbound::tools::SceneScript, std::string> script =
            unbound::tools::parseSceneArgs(scene_views);
        if (std::holds_alternative<std::string>(script)) {
            std::fprintf(stderr, "bench: %s\n", std::get<std::string>(script).c_str());
            return k_exit_bad_argument;
        }
        unbound::tools::SceneScript const& scene = std::get<unbound::tools::SceneScript>(script);
        unbound::GameMap map;
        unbound::GameConfig config;
        try {
            map = unbound::tools::resolveSceneMap(scene.map_name);
            unbound::app::installLoadoutChoices();
            bool const saved_loadouts =
                std::ranges::any_of(scene.agents, [](unbound::tools::SceneAgentSpec const& agent) {
                    return agent.loadout_index != 0;
                });
            if (saved_loadouts) config = unbound::loadGameConfigFromDomains(resolveConfigDir());
        } catch (std::exception const& e) {
            std::fprintf(stderr, "bench: %s\n", e.what());
            return k_exit_load_failed;
        }
        result = unbound::bench::runSceneBench(scene, map, config, debris);
    } else {
        try {
            unbound::replay::DecodedReplay const replay =
                unbound::replay::decodeReplay(readFile(*bench_args.replay_path));
            unbound::GameMap const map = unbound::loadMap(unbound::platform::resolveRuntimePath(
                "maps/" + replay.header.map_stem + std::string(unbound::k_map_file_extension)));
            unbound::app::installLoadoutChoices();
            unbound::bench::ReplayBenchOptions options;
            options.viewer = bench_args.viewer;
            options.debris = debris;
            options.from = secondsToNs(bench_args.from_s.value_or(0.0));
            if (bench_args.to_s.has_value()) options.to = secondsToNs(*bench_args.to_s);
            result = unbound::bench::runReplayBench(replay, map, options);
        } catch (std::exception const& e) {
            std::fprintf(stderr, "bench: %s\n", e.what());
            return k_exit_load_failed;
        }
    }

    if (!unbound::profile::writeCapture(bench_args.out_dir, bench_args.label, result.threads)) {
        return k_exit_write_failed;
    }
    printResult(result);
    return 0;
}
