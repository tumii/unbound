#include "tools/bench/client_frame_work.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/visibility/knowledge.hpp"
#include "tools/scene_viewer/scene_runner.hpp"
#include "tools/scene_viewer/scene_script.hpp"
#include "unbound/common/units.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/wrist_laser.hpp"
#include "unbound/profile/thread_profile.hpp"

namespace unbound::bench {
namespace {

struct SteppedScene {
    GameMap map;
    WorldState world;
};

// The scene of `args` (after a "--out" this test never writes) stepped through tick `last_tick`.
SteppedScene steppedScene(std::vector<std::string_view> args, std::int64_t last_tick) {
    args.insert(args.begin(), {"--out", "unused", "--map", "flat"});
    auto const parsed = tools::parseSceneArgs(args);
    EXPECT_TRUE(std::holds_alternative<tools::SceneScript>(parsed));
    tools::SceneScript const& script = std::get<tools::SceneScript>(parsed);
    tools::SceneSetup setup = tools::buildSceneSetup(script, flatFloor(), GameConfig{});
    WorldState world = setup.world;
    for (std::int64_t tick = 0; tick <= last_tick; ++tick) {
        world = tools::stepScene(script, world, setup.map, tick).world;
    }
    return {setup.map, world};
}

class ClientFrameWorkTest : public ::testing::Test {
   protected:
    void SetUp() override { m_previous = profile::install(nullptr); }
    void TearDown() override { profile::install(m_previous); }

   private:
    profile::ThreadProfile* m_previous = nullptr;
};

TEST_F(ClientFrameWorkTest, RecordsTheFourScopesInOrderPerRun) {
    SteppedScene const s = steppedScene({"--agent", "x=5000,team=2"}, 5);
    profile::ThreadProfile p(profile::ThreadProfileSettings{"main", {}, 0, {}});
    profile::install(&p);
    ClientFrameWork work;
    for (std::int64_t i = 0; i < 2; ++i) {
        p.beginFrame(i * 100);
        (void)work.run(s.world, nullptr, 0, PlayerControls{}, s.map);
        p.endFrame(i * 100 + 50);
    }
    std::vector<std::string_view> const expected = {"main.ski_lock_face", "main.knowledge",
                                                    "main.previews", "main.ballistic_tilt"};
    profile::ThreadCapture const c = p.capture();
    ASSERT_EQ(c.frames.size(), 2u);
    for (profile::FrameRecord const& f : c.frames) {
        ASSERT_EQ(f.scopes.size(), expected.size());
        for (std::size_t i = 0; i < expected.size(); ++i) {
            EXPECT_EQ(f.scopes[i].name, expected[i]);
            EXPECT_EQ(f.scopes[i].depth, 0);
        }
    }
}

TEST_F(ClientFrameWorkTest, ShownWristLaserGivesABeam) {
    SteppedScene const s = steppedScene({"--laser", "--agent", "x=5000,team=2"}, 30);
    ASSERT_TRUE(laserShown(s.world.agents.at(0)));
    ClientFrameWork work;
    EXPECT_TRUE(work.run(s.world, nullptr, 0, PlayerControls{}, s.map).beam.has_value());
}

TEST_F(ClientFrameWorkTest, NoLaserNoBeam) {
    SteppedScene const s = steppedScene({"--agent", "x=5000,team=2"}, 30);
    ASSERT_FALSE(laserShown(s.world.agents.at(0)));
    ClientFrameWork work;
    EXPECT_FALSE(work.run(s.world, nullptr, 0, PlayerControls{}, s.map).beam.has_value());
}

TEST_F(ClientFrameWorkTest, KnowledgeScopeIsRecordedOnEveryRun) {
    SteppedScene const s = steppedScene({"--laser", "--agent", "x=5000,team=2"}, 30);
    profile::ThreadProfile p(profile::ThreadProfileSettings{"main", {}, 0, {}});
    profile::install(&p);
    ClientFrameWork work;
    for (std::int64_t i = 0; i < 3; ++i) {
        p.beginFrame(i * 100);
        (void)work.run(s.world, nullptr, 0, PlayerControls{}, s.map);
        p.endFrame(i * 100 + 50);
    }
    for (profile::FrameRecord const& f : p.capture().frames) {
        int knowledge = 0;
        for (profile::ScopeEvent const& e : f.scopes) {
            knowledge += e.name == "main.knowledge" ? 1 : 0;
        }
        EXPECT_EQ(knowledge, 1);
    }
}

TEST_F(ClientFrameWorkTest, NoKnowledgeBeforeAnyRun) {
    ClientFrameWork const work;
    EXPECT_EQ(work.knowledge().held(), nullptr);
    EXPECT_EQ(work.knowledge().steps(), 0u);
}

TEST_F(ClientFrameWorkTest, RepeatedRunsAtOneTickDoNotStepTheKnowledge) {
    SteppedScene const s = steppedScene({"--agent", "x=5000,team=2"}, 5);
    ClientFrameWork work;
    (void)work.run(s.world, nullptr, 0, PlayerControls{}, s.map);
    work.settle();
    (void)work.run(s.world, nullptr, 0, PlayerControls{}, s.map);
    ASSERT_NE(work.knowledge().held(), nullptr);
    std::uint64_t const steps = work.knowledge().steps();
    EXPECT_EQ(steps, 1u);
    for (int i = 0; i < 3; ++i) {
        (void)work.run(s.world, nullptr, 0, PlayerControls{}, s.map);
        work.settle();
    }
    EXPECT_EQ(work.knowledge().steps(), steps);
    EXPECT_NE(work.knowledge().held(), nullptr);
}

TEST_F(ClientFrameWorkTest, KnowledgeStepsOnceAPeriodHasPassed) {
    std::int64_t const period_ticks = toNanos(visibility::k_knowledge_period) / k_physics_tick_ns;
    SteppedScene const early = steppedScene({"--agent", "x=5000,team=2"}, 5);
    SteppedScene const almost = steppedScene({"--agent", "x=5000,team=2"}, 5 + period_ticks - 1);
    SteppedScene const due = steppedScene({"--agent", "x=5000,team=2"}, 5 + period_ticks);
    ClientFrameWork work;
    (void)work.run(early.world, nullptr, 0, PlayerControls{}, early.map);
    work.settle();
    (void)work.run(almost.world, nullptr, 0, PlayerControls{}, almost.map);
    work.settle();
    EXPECT_EQ(work.knowledge().steps(), 1u);
    (void)work.run(due.world, nullptr, 0, PlayerControls{}, due.map);
    work.settle();
    (void)work.run(due.world, nullptr, 0, PlayerControls{}, due.map);
    EXPECT_EQ(work.knowledge().steps(), 2u);
}

TEST_F(ClientFrameWorkTest, NoInstalledProfileGivesTheSameOverlays) {
    SteppedScene const s = steppedScene({"--laser", "--agent", "x=5000,team=2"}, 30);
    ClientFrameWork unprofiled;
    app::PreviewOverlays const plain = unprofiled.run(s.world, nullptr, 0, PlayerControls{}, s.map);

    profile::ThreadProfile p(profile::ThreadProfileSettings{"main", {}, 0, {}});
    profile::install(&p);
    p.beginFrame(0);
    ClientFrameWork profiled;
    app::PreviewOverlays const recorded =
        profiled.run(s.world, nullptr, 0, PlayerControls{}, s.map);
    p.endFrame(10);

    EXPECT_EQ(plain.beam.has_value(), recorded.beam.has_value());
    EXPECT_EQ(plain.tubes.size(), recorded.tubes.size());
    EXPECT_EQ(plain.agent_beams.size(), recorded.agent_beams.size());
    EXPECT_EQ(plain.turret_beams.size(), recorded.turret_beams.size());
    EXPECT_EQ(plain.lasered_agent, recorded.lasered_agent);
    EXPECT_EQ(plain.grapple_aim.has_value(), recorded.grapple_aim.has_value());
}

TEST_F(ClientFrameWorkTest, OverlaysCaptureHoldsOneFrameOfPartsThenTiltsPerJob) {
    SteppedScene const early = steppedScene({"--laser", "--agent", "x=5000,team=2"}, 30);
    SteppedScene const later = steppedScene({"--laser", "--agent", "x=5000,team=2"}, 31);
    ClientFrameWork work;
    (void)work.run(early.world, nullptr, 0, PlayerControls{}, early.map);
    work.settle();
    (void)work.run(later.world, nullptr, 0, PlayerControls{}, later.map);
    work.settle();
    profile::ThreadCapture const c = work.overlaysCapture();
    EXPECT_EQ(c.thread_name, "overlays");
    ASSERT_FALSE(c.frames.empty());
    for (profile::FrameRecord const& f : c.frames) {
        std::vector<std::string_view> depth_zero;
        for (profile::ScopeEvent const& e : f.scopes) {
            if (e.depth == 0) depth_zero.push_back(e.name);
        }
        EXPECT_EQ(depth_zero, (std::vector<std::string_view>{"overlays.parts", "overlays.tilts"}));
    }
}

}  // namespace
}  // namespace unbound::bench
