/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// runStagedLoad through the headless OffscreenRenderer boot. Every case needs a GPU and a display
// and skips when the boot fails, like renderer_map_swap_test. The ordering case is the plan's
// smoke scenario: the same entry point the client's map change runs.

#include "src/unbound/app/staged_load.hpp"

#include <SDL3/SDL.h>

#include <cstdint>
#include <functional>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/app/offscreen_renderer.hpp"
#include "src/unbound/shell/load_progress.hpp"
#include "src/unbound/world/map_data.hpp"
#include "tools/cpp/runfiles/runfiles.h"

namespace unbound::app {
namespace {

using bazel::tools::cpp::runfiles::Runfiles;

constexpr int k_width = 320;
constexpr int k_height = 180;

GameMap const& testMap() {
    static GameMap const k_map = [] {
        std::string error;
        std::unique_ptr<Runfiles> const runfiles(Runfiles::CreateForTest(&error));
        if (runfiles == nullptr) {
            ADD_FAILURE() << "Runfiles::CreateForTest failed: " << error;
            return GameMap{};
        }
        return loadMap(runfiles->Rlocation("unbound/maps/ubdev_rolling_hills.map.ubd"));
    }();
    return k_map;
}

class StagedLoadTest : public ::testing::Test {
   protected:
    void SetUp() override {
        m_boot = OffscreenRenderer::create("staged_load_test", testMap(), k_width, k_height);
        if (m_boot == nullptr) {
            GTEST_SKIP() << "no display or GPU for the offscreen renderer";
        }
    }

    // A counter clock: each call advances 1 ms, so durations are exact and non-decreasing.
    std::function<std::int64_t()> counterClock() {
        return [this] { return m_clock += 1'000'000; };
    }

    StagedLoadEnd run(shell::LoadProgress& progress,
                      std::vector<std::function<void()>> const& steps) {
        return runStagedLoad(m_boot->renderer(), progress, "loading test (mode)", steps, k_width,
                             k_height, counterClock());
    }

    std::unique_ptr<OffscreenRenderer> m_boot;
    std::int64_t m_clock = 0;
};

std::vector<std::function<void()>> appendingSteps(std::vector<int>& ran, int count) {
    std::vector<std::function<void()>> steps;
    for (int i = 0; i < count; ++i) {
        steps.emplace_back([&ran, i] { ran.push_back(i); });
    }
    return steps;
}

TEST_F(StagedLoadTest, StepsRunInOrderAndFinishTheLoad) {
    shell::LoadProgress progress = shell::startLoadProgress("maps/x.map.ubd", {"a", "b", "c"}, 0);
    std::vector<int> ran;
    EXPECT_EQ(run(progress, appendingSteps(ran, 3)), StagedLoadEnd::k_done);
    EXPECT_EQ(ran, (std::vector<int>{0, 1, 2}));
    EXPECT_TRUE(shell::loadFinished(progress));
    EXPECT_EQ(progress.durations_ns.size(), 3u);
}

TEST_F(StagedLoadTest, AlreadyFinishedStepIsKeptAndTheRestRun) {
    shell::LoadProgress progress = shell::startLoadProgress("maps/x.map.ubd", {"a", "b", "c"}, 0);
    shell::finishLoadStep(progress, 5);
    std::vector<int> ran;
    EXPECT_EQ(run(progress, appendingSteps(ran, 2)), StagedLoadEnd::k_done);
    EXPECT_EQ(ran, (std::vector<int>{0, 1}));
    EXPECT_TRUE(shell::loadFinished(progress));
    ASSERT_EQ(progress.durations_ns.size(), 3u);
    EXPECT_EQ(progress.durations_ns[0], 5);
}

TEST_F(StagedLoadTest, ThrowingStepPropagatesAndStopsTheLoad) {
    shell::LoadProgress progress = shell::startLoadProgress("maps/x.map.ubd", {"a", "b", "c"}, 0);
    std::vector<int> ran;
    std::vector<std::function<void()>> steps;
    steps.emplace_back([&ran] { ran.push_back(0); });
    steps.emplace_back([] { throw std::runtime_error("step failed"); });
    steps.emplace_back([&ran] { ran.push_back(2); });
    EXPECT_THROW((void)run(progress, steps), std::runtime_error);
    EXPECT_EQ(ran, std::vector<int>{0});
    EXPECT_EQ(progress.durations_ns.size(), 1u);
    EXPECT_FALSE(shell::loadFinished(progress));
}

TEST_F(StagedLoadTest, QueuedQuitReturnsBeforeAnyStep) {
    shell::LoadProgress progress = shell::startLoadProgress("maps/x.map.ubd", {"a", "b"}, 0);
    SDL_Event quit{};
    quit.type = SDL_EVENT_QUIT;
    ASSERT_TRUE(SDL_PushEvent(&quit));
    std::vector<int> ran;
    EXPECT_EQ(run(progress, appendingSteps(ran, 2)), StagedLoadEnd::k_quit);
    EXPECT_TRUE(ran.empty());
    EXPECT_TRUE(progress.durations_ns.empty());
}

TEST_F(StagedLoadTest, EmptyStepsOnFinishedProgressIsDone) {
    shell::LoadProgress progress = shell::startLoadProgress("maps/x.map.ubd", {"a"}, 0);
    shell::finishLoadStep(progress, 3);
    EXPECT_EQ(run(progress, {}), StagedLoadEnd::k_done);
    EXPECT_EQ(progress.durations_ns, std::vector<std::int64_t>{3});
}

}  // namespace
}  // namespace unbound::app
