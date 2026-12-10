/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "tools/bench/bench_runner.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <string_view>
#include <utility>

#if defined(__linux__)
#include <pthread.h>
#include <sched.h>
#endif

#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/session/live_profile.hpp"
#include "src/unbound/session/step_timing_scopes.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "tools/bench/client_frame_work.hpp"
#include "tools/scene_viewer/scene_runner.hpp"
#include "unbound/profile/thread_profile.hpp"
#include "unbound/state/rules.hpp"

namespace unbound::bench {

namespace {

constexpr std::size_t k_viewer_payload_bytes = 8;

/// \brief The two bench profiles, every frame kept.
struct BenchProfiles {
    profile::ThreadProfile sim{
        profile::ThreadProfileSettings{"sim", std::nullopt, 0, k_physics_tick_ns}};
    profile::ThreadProfile main{
        profile::ThreadProfileSettings{"main", std::nullopt, 0, profile::k_main_frame_budget_ns}};
};

/// \brief `before` stepped by `input` as one "sim" frame on `profiles.sim`.
WorldState simFrame(BenchProfiles& profiles, WorldState const& before, WorldInput const& input,
                    GameMap const& map) {
    app::ProfileInstall const install(&profiles.sim);
    profile::FrameScope const frame;
    profile::Scope const step_scope("sim.step_world");
    WorldStepTiming timing;
    WorldState next = stepWorld(before, input, map, &timing);
    app::recordStepTiming(timing);
    return next;
}

/// \brief One "main" frame of `work` on `profiles.main`, then `work.settle()` outside the frame.
void mainFrame(BenchProfiles& profiles, ClientFrameWork& work, WorldState const& world,
               WorldPresentation const* presentation, std::uint64_t viewer,
               PlayerControls const& held, GameMap const& map) {
    {
        app::ProfileInstall const install(&profiles.main);
        profile::FrameScope const frame;
        static_cast<void>(work.run(world, presentation, viewer, held, map));
    }
    work.settle();
}

/// \brief Whether `world` holds an agent with `agent_id`.
bool hasAgent(WorldState const& world, std::uint64_t agent_id) {
    return std::ranges::any_of(world.agents, [agent_id](PlayerState const& agent) {
        return agent.spawn.agent_id == agent_id;
    });
}

/// \brief The little-endian u64 of a k_viewer payload.
/// \pre `payload.size() == k_viewer_payload_bytes`.
std::uint64_t viewerOf(std::vector<std::byte> const& payload) {
    std::uint64_t agent_id = 0;
    for (std::size_t i = 0; i < k_viewer_payload_bytes; ++i) {
        agent_id |= static_cast<std::uint64_t>(payload[i]) << (8 * i);
    }
    return agent_id;
}

/// \brief The result of `profiles` and `work`'s knowledge, overlays and (when enabled) debris
///   threads with the given
///   counts.
BenchResult resultOf(BenchProfiles const& profiles, ClientFrameWork& work, std::size_t agents_first,
                     std::size_t agents_last) {
    BenchResult result;
    result.threads.push_back(profiles.sim.capture());
    result.threads.push_back(profiles.main.capture());
    result.threads.push_back(work.knowledgeCapture());
    result.threads.push_back(work.overlaysCapture());
    if (std::optional<profile::ThreadCapture> debris = work.debrisCapture()) {
        result.threads.push_back(std::move(*debris));
    }
    result.agents_first = agents_first;
    result.agents_last = agents_last;
    result.ticks = static_cast<std::int64_t>(result.threads.front().frames.size());
    return result;
}

}  // namespace

bool benchPinningEnabled(char const* no_pin_value) {
    if (no_pin_value == nullptr) return true;
    std::string_view const text(no_pin_value);
    return text.empty() || text == "0";
}

#if defined(__linux__)

BenchThreadPin::BenchThreadPin(bool enabled) {
    if (!enabled) return;
    cpu_set_t saved;
    CPU_ZERO(&saved);
    if (pthread_getaffinity_np(pthread_self(), sizeof(saved), &saved) != 0) return;
    int const cpu = sched_getcpu();
    if (cpu < 0 || cpu >= CPU_SETSIZE) return;
    cpu_set_t one;
    CPU_ZERO(&one);
    CPU_SET(cpu, &one);
    if (pthread_setaffinity_np(pthread_self(), sizeof(one), &one) != 0) return;
    m_saved_mask.resize(sizeof(saved));
    std::memcpy(m_saved_mask.data(), &saved, sizeof(saved));
    m_cpu = cpu;
}

BenchThreadPin::~BenchThreadPin() {
    if (!m_cpu.has_value()) return;
    cpu_set_t saved;
    std::memcpy(&saved, m_saved_mask.data(), sizeof(saved));
    static_cast<void>(pthread_setaffinity_np(pthread_self(), sizeof(saved), &saved));
}

#else

BenchThreadPin::BenchThreadPin(bool /*enabled*/) {}

BenchThreadPin::~BenchThreadPin() = default;

#endif

BenchResult runSceneBench(tools::SceneScript const& script, GameMap const& base_map,
                          GameConfig const& config, DebrisBenchOptions debris) {
    tools::SceneSetup setup = tools::buildSceneSetup(script, base_map, config);
    BenchProfiles profiles;
    ClientFrameWork work(debris);
    work.startDebrisWorker(setup.map);
    BenchThreadPin const pin(benchPinningEnabled(std::getenv(k_bench_no_pin_env)));
    WorldState world = std::move(setup.world);
    std::size_t const agents_first = world.agents.size();
    std::int64_t const last_tick = tools::lastSceneTick(script);
    for (std::int64_t tick = 0; tick <= last_tick; ++tick) {
        WorldInput const input = tools::sceneInputsForTick(script, world, tick);
        PlayerControls ego_controls;
        for (std::size_t k = 0; k < world.agents.size() && k < input.agent_inputs.size(); ++k) {
            if (world.agents[k].spawn.agent_id == 0) ego_controls = input.agent_inputs[k].controls;
        }
        world = simFrame(profiles, world, input, setup.map);
        if (hasAgent(world, 0)) {
            mainFrame(profiles, work, world, nullptr, 0, ego_controls, setup.map);
        }
    }
    return resultOf(profiles, work, agents_first, world.agents.size());
}

BenchResult runReplayBench(replay::DecodedReplay const& replay, GameMap const& map,
                           ReplayBenchOptions const& options) {
    BenchProfiles profiles;
    ClientFrameWork work(options.debris);
    work.startDebrisWorker(map);
    BenchThreadPin const pin(benchPinningEnabled(std::getenv(k_bench_no_pin_env)));
    replay::ChainDecoder decoder;
    std::optional<WorldState> current;
    WorldPresentation current_presentation;
    NanosecondI64 current_time{};
    std::optional<WorldState> before;
    std::optional<std::uint64_t> file_viewer;
    std::optional<std::size_t> agents_first;
    std::size_t agents_last = 0;
    bool main_frame_pending = false;
    auto in_window = [&options](NanosecondI64 time) {
        return time >= options.from && (!options.to.has_value() || time <= *options.to);
    };
    auto flush_pending = [&]() {
        if (!main_frame_pending) return;
        main_frame_pending = false;
        std::optional<std::uint64_t> const viewer =
            options.viewer.has_value() ? options.viewer : file_viewer;
        if (viewer.has_value() && hasAgent(*current, *viewer)) {
            mainFrame(profiles, work, *current, &current_presentation, *viewer, PlayerControls{},
                      map);
        }
    };
    for (replay::Record const& record : replay.records) {
        if (record.kind == replay::RecordKind::k_viewer) {
            if (record.payload.size() == k_viewer_payload_bytes) {
                file_viewer = viewerOf(record.payload);
            }
            continue;
        }
        bool const world_record = record.kind == replay::RecordKind::k_world_key ||
                                  record.kind == replay::RecordKind::k_world_delta;
        bool const input_record = record.kind == replay::RecordKind::k_input_key ||
                                  record.kind == replay::RecordKind::k_input_delta;
        if (!world_record && !input_record) continue;
        flush_pending();
        if (record.kind == replay::RecordKind::k_world_key) file_viewer.reset();
        std::optional<std::vector<std::byte>> const bytes = decoder.feed(record);
        if (!bytes.has_value()) continue;
        if (world_record) {
            WorldPresentation presentation;
            WorldState world = deserializeWorldState(*bytes, nullptr, &presentation);
            before = std::move(current);
            current = std::move(world);
            current_presentation = std::move(presentation);
            current_time = record.time;
            if (!in_window(record.time)) continue;
            if (!agents_first.has_value()) agents_first = current->agents.size();
            agents_last = current->agents.size();
            main_frame_pending = true;
            continue;
        }
        WorldInput const input = deserializeWorldInput(*bytes);
        if (!in_window(record.time) || !current.has_value() || current_time != record.time ||
            !before.has_value()) {
            continue;
        }
        WorldState stepped_from = *before;
        stepped_from.rules.constraint = freeHeading();
        static_cast<void>(simFrame(profiles, stepped_from, input, map));
    }
    flush_pending();
    return resultOf(profiles, work, agents_first.value_or(0), agents_last);
}

}  // namespace unbound::bench
