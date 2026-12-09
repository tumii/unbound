/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "tools/bench/bench_runner.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <variant>
#include <vector>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/replay/recorder.hpp"
#include "src/unbound/replay/replay_codec.hpp"
#include "src/unbound/replay/stream_memory.hpp"
#include "src/unbound/session/step_timing_scopes.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "tools/bench/bench_args.hpp"
#include "tools/scene_viewer/scene_runner.hpp"
#include "tools/scene_viewer/scene_script.hpp"
#include "unbound/common/units.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/profile/capture_json.hpp"
#include "unbound/profile/thread_profile.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/world.hpp"

#if defined(__linux__)
#include <pthread.h>
#include <sched.h>
#endif

namespace unbound::bench {
namespace {

tools::SceneScript sceneOf(std::vector<std::string_view> const& args) {
    auto const parsed = tools::parseSceneArgs(args);
    EXPECT_TRUE(std::holds_alternative<tools::SceneScript>(parsed))
        << std::get_if<std::string>(&parsed)->c_str();
    return std::holds_alternative<tools::SceneScript>(parsed) ? std::get<tools::SceneScript>(parsed)
                                                              : tools::SceneScript{};
}

tools::SceneScript threeAgents() {
    return sceneOf({"--out", "unused", "--map", "flat", "--until", "200", "--agent",
                    "x=5000,team=2", "--agent", "x=-5000,team=2"});
}

std::vector<std::tuple<std::string, int, std::size_t>> structureOf(BenchResult const& r) {
    std::vector<std::tuple<std::string, int, std::size_t>> out;
    for (profile::ThreadCapture const& t : r.threads) {
        out.emplace_back(t.thread_name, -1, t.frames.size());
        for (profile::FrameRecord const& f : t.frames) {
            for (profile::ScopeEvent const& e : f.scopes) {
                out.emplace_back(std::string(e.name), e.depth, 0);
            }
        }
    }
    return out;
}

// -- WorldStepTiming ------------------------------------------------------------------------

TEST(BenchPinningTest, OnUnlessTheOptOutVariableIsSet) {
    ::unsetenv(k_bench_no_pin_env);
    EXPECT_TRUE(benchPinningEnabled());
    ::setenv(k_bench_no_pin_env, "0", 1);
    EXPECT_TRUE(benchPinningEnabled());
    ::setenv(k_bench_no_pin_env, "", 1);
    EXPECT_TRUE(benchPinningEnabled());
    ::setenv(k_bench_no_pin_env, "1", 1);
    EXPECT_FALSE(benchPinningEnabled());
    ::unsetenv(k_bench_no_pin_env);
}

TEST(BenchThreadPinTest, DisabledLeavesTheThreadUnpinned) {
    BenchThreadPin const pin(false);
    EXPECT_FALSE(pin.pinnedCpu().has_value());
}

#if defined(__linux__)

cpu_set_t currentAffinity() {
    cpu_set_t mask;
    CPU_ZERO(&mask);
    EXPECT_EQ(pthread_getaffinity_np(pthread_self(), sizeof(mask), &mask), 0);
    return mask;
}

TEST(BenchThreadPinTest, PinsToOneCpuAndRestoresTheMask) {
    cpu_set_t const before = currentAffinity();
    {
        BenchThreadPin const pin(true);
        ASSERT_TRUE(pin.pinnedCpu().has_value());
        cpu_set_t pinned = currentAffinity();
        EXPECT_EQ(CPU_COUNT(&pinned), 1);
        EXPECT_TRUE(CPU_ISSET(*pin.pinnedCpu(), &pinned));
        EXPECT_TRUE(CPU_ISSET(*pin.pinnedCpu(), &before));
    }
    cpu_set_t after = currentAffinity();
    EXPECT_TRUE(CPU_EQUAL(&after, &before));
}

#endif

TEST(WorldStepTimingTest, PhasesSumToTotalAndNeverChangeTheWorld) {
    tools::SceneScript const script = sceneOf({"--out", "unused", "--map", "flat", "--flags",
                                               "--agent", "x=8000,team=2", "--do", "fire@0"});
    tools::SceneSetup const setup = tools::buildSceneSetup(script, flatFloor(), GameConfig{});
    WorldState world = setup.world;
    std::int64_t tick = 0;
    for (; tick < 50 && world.projectiles.empty(); ++tick) {
        world = tools::stepScene(script, world, setup.map, tick).world;
    }
    ASSERT_FALSE(world.projectiles.empty());
    ASSERT_GE(world.agents.size(), 2u);
    ASSERT_FALSE(world.flags.empty());

    WorldInput const input = tools::sceneInputsForTick(script, world, tick);
    WorldStepTiming timing;
    WorldState const timed = stepWorld(world, input, setup.map, &timing);
    WorldState const untimed = stepWorld(world, input, setup.map);

    for (std::int64_t const phase :
         {timing.solids_ns, timing.agents_ns, timing.projectiles_ns, timing.collisions_ns,
          timing.tethers_mines_ns, timing.explosions_ns, timing.deployables_ns, timing.flags_ns,
          timing.finish_ns}) {
        EXPECT_GE(phase, 0);
    }
    EXPECT_EQ(timing.solids_ns + timing.agents_ns + timing.projectiles_ns + timing.collisions_ns +
                  timing.tethers_mines_ns + timing.explosions_ns + timing.deployables_ns +
                  timing.flags_ns + timing.finish_ns,
              timing.total_ns);
    EXPECT_GT(timing.started_ns, 0);
    EXPECT_EQ(timing.agent_count, static_cast<int>(timed.agents.size()));
    EXPECT_EQ(timing.projectile_count, static_cast<int>(timed.projectiles.size()));
    EXPECT_EQ(serializeWorldState(timed), serializeWorldState(untimed));
}

// -- runSceneBench --------------------------------------------------------------------------

TEST(RunSceneBenchTest, SimThenMainWithOneFramePerTick) {
    BenchResult const r = runSceneBench(threeAgents(), flatFloor(), GameConfig{});
    ASSERT_EQ(r.threads.size(), 4u);
    EXPECT_EQ(r.threads[0].thread_name, "sim");
    EXPECT_EQ(r.threads[1].thread_name, "main");
    EXPECT_EQ(r.threads[2].thread_name, "knowledge");
    EXPECT_EQ(r.threads[3].thread_name, "overlays");
    EXPECT_FALSE(r.threads[2].frames.empty());
    for (profile::FrameRecord const& f : r.threads[2].frames) {
        int steps = 0;
        for (profile::ScopeEvent const& e : f.scopes) {
            steps += e.depth == 0 && e.name == "knowledge.step" ? 1 : 0;
        }
        EXPECT_EQ(steps, 1);
    }
    EXPECT_EQ(r.threads[0].frames.size(), 21u);
    EXPECT_EQ(r.ticks, 21);
    EXPECT_EQ(r.agents_first, 3u);
    EXPECT_EQ(r.agents_last, 3u);
    // Nobody fires, so agent 0 lives through every tick.
    EXPECT_EQ(r.threads[1].frames.size(), r.threads[0].frames.size());
}

TEST(RunSceneBenchTest, EverySimFrameIsStepWorldOverTheNinePhases) {
    BenchResult const r = runSceneBench(threeAgents(), flatFloor(), GameConfig{});
    ASSERT_FALSE(r.threads.empty());
    for (profile::FrameRecord const& f : r.threads[0].frames) {
        ASSERT_EQ(f.scopes.size(), 10u);
        EXPECT_EQ(f.scopes[0].name, "sim.step_world");
        EXPECT_EQ(f.scopes[0].depth, 0);
        std::int64_t phases = 0;
        for (std::size_t i = 0; i < 9; ++i) {
            EXPECT_EQ(f.scopes[i + 1].name, app::k_step_phase_scope_names[i]);
            EXPECT_EQ(f.scopes[i + 1].depth, 1);
            phases += f.scopes[i + 1].duration_ns;
        }
        EXPECT_GE(f.scopes[0].duration_ns, phases);
    }
}

TEST(RunSceneBenchTest, TwoRunsHaveTheSameStructure) {
    BenchResult const a = runSceneBench(threeAgents(), flatFloor(), GameConfig{});
    BenchResult const b = runSceneBench(threeAgents(), flatFloor(), GameConfig{});
    EXPECT_EQ(structureOf(a), structureOf(b));
}

TEST(RunSceneBenchTest, RestoresTheInstalledProfile) {
    profile::ThreadProfile mine(profile::ThreadProfileSettings{"mine", {}, 0, {}});
    profile::ThreadProfile* const previous = profile::install(&mine);
    std::ignore = runSceneBench(threeAgents(), flatFloor(), GameConfig{});
    EXPECT_EQ(profile::current(), &mine);
    EXPECT_EQ(mine.retainedFrames(), 0u);
    profile::install(previous);
}

// -- runReplayBench -------------------------------------------------------------------------

constexpr std::int64_t k_replay_ticks = 12;

// A recording of `k_replay_ticks` stepped ticks of a three-agent flat scene, encoded and decoded.
replay::DecodedReplay recordedReplay(replay::Role role, std::optional<std::uint64_t> file_viewer) {
    tools::SceneScript const script = threeAgents();
    tools::SceneSetup const setup = tools::buildSceneSetup(script, flatFloor(), GameConfig{});
    replay::Recorder recorder(role, replay::Fidelity::k_high);
    replay::StreamMemory memory;
    memory.setViewer(file_viewer);
    WorldState world = setup.world;
    for (std::int64_t tick = 0; tick < k_replay_ticks; ++tick) {
        WorldInput const input = tools::sceneInputsForTick(script, world, tick);
        if (tick > 0) {
            world = stepWorld(world, input, setup.map);
        }
        if (role == replay::Role::k_server) {
            recorder.recordServerTick(world, &input, {}, memory);
        } else {
            recorder.beginClientTick();
            // The viewer reaches the file only through each key's group (memory.viewer()).
            recorder.recordPresentedWorld(world, memory);
        }
    }
    std::vector<std::byte> bytes =
        replay::encodeHeader(replay::Header{.role = role,
                                            .fidelity = replay::Fidelity::k_high,
                                            .map_stem = "flat",
                                            .started_unix_s = 0});
    for (replay::Record const& record : recorder.takeRecords()) {
        std::vector<std::byte> const encoded = replay::encodeRecord(record);
        bytes.insert(bytes.end(), encoded.begin(), encoded.end());
    }
    return replay::decodeReplay(bytes);
}

// A non-ego agent id every world `recordedReplay` records holds, stepping the same scene (0 when
// there is none).
std::uint64_t agentIdInEveryRecordedWorld() {
    tools::SceneScript const script = threeAgents();
    tools::SceneSetup const setup = tools::buildSceneSetup(script, flatFloor(), GameConfig{});
    WorldState world = setup.world;
    std::vector<std::uint64_t> ids;
    for (PlayerState const& agent : world.agents) {
        if (agent.spawn.agent_id != k_ego_agent_id) ids.push_back(agent.spawn.agent_id);
    }
    for (std::int64_t tick = 1; tick < k_replay_ticks; ++tick) {
        world = stepWorld(world, tools::sceneInputsForTick(script, world, tick), setup.map);
        std::erase_if(ids, [&](std::uint64_t const id) {
            return std::ranges::none_of(world.agents, [id](PlayerState const& agent) {
                return agent.spawn.agent_id == id;
            });
        });
    }
    EXPECT_FALSE(ids.empty()) << "no agent lives through every recorded tick";
    return ids.empty() ? 0 : ids.front();
}

std::size_t simFrames(BenchResult const& r) { return r.threads.at(0).frames.size(); }
std::size_t mainFrames(BenchResult const& r) { return r.threads.at(1).frames.size(); }

TEST(RunReplayBenchTest, ServerFileGivesOneSimFrameFewerThanTicks) {
    replay::DecodedReplay const file = recordedReplay(replay::Role::k_server, std::nullopt);
    BenchResult const r = runReplayBench(file, flatFloor(), ReplayBenchOptions{});
    EXPECT_EQ(r.threads.at(0).thread_name, "sim");
    EXPECT_EQ(r.threads.at(1).thread_name, "main");
    EXPECT_EQ(simFrames(r), static_cast<std::size_t>(k_replay_ticks - 1));
    EXPECT_EQ(mainFrames(r), 0u);
    EXPECT_EQ(r.agents_first, 3u);
    EXPECT_EQ(r.agents_last, 3u);
}

TEST(RunReplayBenchTest, ViewerOptionGivesOneMainFramePerWorld) {
    replay::DecodedReplay const file = recordedReplay(replay::Role::k_server, std::nullopt);
    BenchResult const r =
        runReplayBench(file, flatFloor(), ReplayBenchOptions{.viewer = 0, .from = {}, .to = {}});
    EXPECT_EQ(mainFrames(r), static_cast<std::size_t>(k_replay_ticks));
    EXPECT_EQ(simFrames(r), static_cast<std::size_t>(k_replay_ticks - 1));
}

TEST(RunReplayBenchTest, FromAndToLimitBothFrameKindsInclusively) {
    replay::DecodedReplay const file = recordedReplay(replay::Role::k_server, std::nullopt);
    ReplayBenchOptions const options{.viewer = 0,
                                     .from = fromNanos(2 * k_physics_tick_ns),
                                     .to = fromNanos(5 * k_physics_tick_ns)};
    BenchResult const r = runReplayBench(file, flatFloor(), options);
    EXPECT_EQ(mainFrames(r), 4u);
    EXPECT_EQ(simFrames(r), 4u);
}

TEST(RunReplayBenchTest, ClientFileWithViewerGivesMainFramesOnly) {
    replay::DecodedReplay const file = recordedReplay(replay::Role::k_client, 0);
    BenchResult const r = runReplayBench(file, flatFloor(), ReplayBenchOptions{});
    EXPECT_EQ(simFrames(r), 0u);
    // The key's own k_viewer, written after it at the same time, counts for it and every delta
    // after it: one main frame per world record.
    EXPECT_EQ(mainFrames(r), static_cast<std::size_t>(k_replay_ticks));
}

TEST(RunReplayBenchTest, ViewerPayloadThatIsNotEightBytesIsIgnored) {
    replay::DecodedReplay file = recordedReplay(replay::Role::k_client, 0);
    std::size_t viewers = 0;
    for (replay::Record& record : file.records) {
        if (record.kind == replay::RecordKind::k_viewer) {
            record.payload.resize(4);
            ++viewers;
        }
    }
    ASSERT_GT(viewers, 0u);
    BenchResult const r = runReplayBench(file, flatFloor(), ReplayBenchOptions{});
    EXPECT_EQ(mainFrames(r), 0u);
}

TEST(RunReplayBenchTest, EightByteViewerPayloadNamesTheAgent) {
    replay::DecodedReplay file = recordedReplay(replay::Role::k_client, 0);
    std::uint64_t const agent_id = agentIdInEveryRecordedWorld();
    ASSERT_NE(agent_id, 0u);
    for (replay::Record& record : file.records) {
        if (record.kind == replay::RecordKind::k_viewer) {
            record.payload.assign(8, std::byte{0});
            for (std::size_t byte = 0; byte < 8; ++byte) {
                record.payload[byte] = static_cast<std::byte>((agent_id >> (8 * byte)) & 0xffU);
            }
        }
    }
    BenchResult const r = runReplayBench(file, flatFloor(), ReplayBenchOptions{});
    EXPECT_EQ(mainFrames(r), static_cast<std::size_t>(k_replay_ticks));
}

TEST(RunReplayBenchTest, CorruptedDeltaThrows) {
    replay::DecodedReplay file = recordedReplay(replay::Role::k_server, std::nullopt);
    bool corrupted = false;
    for (replay::Record& record : file.records) {
        if (record.kind == replay::RecordKind::k_world_delta) {
            record.payload.assign(3, std::byte{0xff});
            corrupted = true;
            break;
        }
    }
    ASSERT_TRUE(corrupted);
    EXPECT_THROW(std::ignore = runReplayBench(
                     file, flatFloor(), ReplayBenchOptions{.viewer = 0, .from = {}, .to = {}}),
                 std::runtime_error);
}

// -- Smoke: bench end to end ----------------------------------------------------------------

TEST(BenchSmokeTest, SceneBenchSummaryNamesEveryScope) {
    auto const parsed_args =
        parseBenchArgs({"--out", "unused/run", "--scene", "--map", "flat", "--until", "1000",
                        "--laser", "--agent", "x=20000,team=2,yaw=180", "--ego-team", "1"});
    ASSERT_TRUE(std::holds_alternative<BenchArgs>(parsed_args));
    BenchArgs const& args = std::get<BenchArgs>(parsed_args);
    std::vector<std::string_view> scene_args(args.scene_args.begin(), args.scene_args.end());
    scene_args.push_back("--out");
    scene_args.push_back(args.out_dir);
    BenchResult const r = runSceneBench(sceneOf(scene_args), flatFloor(), GameConfig{});
    std::string const json = profile::summaryJson("scene", r.threads);

    EXPECT_NE(json.find(R"("name":"sim")"), std::string::npos);
    EXPECT_NE(json.find(R"("name":"main")"), std::string::npos);
    EXPECT_NE(json.find(R"("name":"sim.step_world")"), std::string::npos);
    for (std::string_view const name : app::k_step_phase_scope_names) {
        EXPECT_NE(json.find("\"name\":\"" + std::string(name) + "\""), std::string::npos) << name;
    }
    for (std::string_view const name :
         {"main.ski_lock_face", "main.knowledge", "main.previews", "main.ballistic_tilt"}) {
        EXPECT_NE(json.find("\"name\":\"" + std::string(name) + "\""), std::string::npos) << name;
    }

    std::size_t const main_frames = mainFrames(r);
    ASSERT_GT(main_frames, 0u);
    std::string const frames_with = "\"frames_with\":" + std::to_string(main_frames) + ",";
    std::size_t const previews = json.find(R"("name":"main.previews")");
    ASSERT_NE(previews, std::string::npos);
    EXPECT_EQ(json.find(frames_with, previews), json.find("\"frames_with\":", previews));
    std::size_t const knowledge = json.find(R"("name":"main.knowledge")");
    ASSERT_NE(knowledge, std::string::npos);
    std::string const calls = "\"calls\":" + std::to_string(main_frames) + ",";
    EXPECT_EQ(json.find(calls, knowledge), json.find("\"calls\":", knowledge));
}

// -- the death-debris mirror --------------------------------------------------------------

DebrisBenchOptions debrisOn(std::optional<std::int64_t> vanish_ms = 100) {
    return DebrisBenchOptions{.enabled = true, .vanish_ms = vanish_ms};
}

TEST(RunSceneBenchDebrisTest, AddsADebrisThreadOfDebrisSteps) {
    BenchResult const r = runSceneBench(threeAgents(), flatFloor(), GameConfig{}, debrisOn());
    ASSERT_EQ(r.threads.size(), 5u);
    EXPECT_EQ(r.threads[4].thread_name, "debris");
    ASSERT_FALSE(r.threads[4].frames.empty());
    for (profile::FrameRecord const& f : r.threads[4].frames) {
        int steps = 0;
        for (profile::ScopeEvent const& e : f.scopes) {
            steps += e.depth == 0 && e.name == "debris.step" ? 1 : 0;
        }
        EXPECT_EQ(steps, 1);
    }
}

TEST(RunSceneBenchDebrisTest, EveryMainFrameEndsWithMainDebris) {
    BenchResult const r = runSceneBench(threeAgents(), flatFloor(), GameConfig{}, debrisOn());
    ASSERT_GE(r.threads.size(), 2u);
    ASSERT_FALSE(r.threads[1].frames.empty());
    for (profile::FrameRecord const& f : r.threads[1].frames) {
        std::vector<std::string_view> top;
        for (profile::ScopeEvent const& e : f.scopes) {
            if (e.depth == 0) top.emplace_back(e.name);
        }
        ASSERT_EQ(top.size(), 5u);
        EXPECT_EQ(top[4], "main.debris");
    }
}

TEST(RunSceneBenchDebrisTest, TwoRunsHaveTheSameStructure) {
    BenchResult const a = runSceneBench(threeAgents(), flatFloor(), GameConfig{}, debrisOn());
    BenchResult const b = runSceneBench(threeAgents(), flatFloor(), GameConfig{}, debrisOn());
    EXPECT_EQ(structureOf(a), structureOf(b));
}

// The skatepark_debris.sh path: bench flags parsed, then the scene bench with the debris mirror.
TEST(BenchSmokeTest, DebrisSceneBenchNamesTheDebrisScopes) {
    auto const parsed_args = parseBenchArgs(
        {"--out", "unused/run", "--debris", "--debris-vanish", "100", "--scene", "--map", "flat",
         "--until", "400", "--agent", "x=5000,team=2", "--agent", "x=-5000,team=2"});
    ASSERT_TRUE(std::holds_alternative<BenchArgs>(parsed_args));
    BenchArgs const& args = std::get<BenchArgs>(parsed_args);
    std::vector<std::string_view> scene_args(args.scene_args.begin(), args.scene_args.end());
    scene_args.push_back("--out");
    scene_args.push_back(args.out_dir);
    BenchResult const r = runSceneBench(
        sceneOf(scene_args), flatFloor(), GameConfig{},
        DebrisBenchOptions{.enabled = args.debris, .vanish_ms = args.debris_vanish_ms});
    std::string const json = profile::summaryJson("scene", r.threads);
    EXPECT_NE(json.find(R"("name":"debris")"), std::string::npos);
    EXPECT_NE(json.find(R"("name":"debris.step")"), std::string::npos);
    EXPECT_NE(json.find(R"("name":"main.debris")"), std::string::npos);
}

}  // namespace
}  // namespace unbound::bench
