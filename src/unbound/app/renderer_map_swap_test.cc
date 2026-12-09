/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Renderer::releaseMap / mapStages / drawLoadingFrame through the headless OffscreenRenderer boot,
// for both backends. Every case skips when the boot fails (no display or GPU here), like the scene
// viewer smoke test.

#include <cstdint>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/app/offscreen_renderer.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/world/color_palette.hpp"
#include "src/unbound/world/map_data.hpp"
#include "tools/cpp/runfiles/runfiles.h"

namespace unbound::app {
namespace {

using bazel::tools::cpp::runfiles::Runfiles;

constexpr int k_width = 320;
constexpr int k_height = 180;

GameMap loadRunfileMap(std::string const& name) {
    std::string error;
    std::unique_ptr<Runfiles> const runfiles(Runfiles::CreateForTest(&error));
    if (runfiles == nullptr) {
        ADD_FAILURE() << "Runfiles::CreateForTest failed: " << error;
        return GameMap{};
    }
    return loadMap(runfiles->Rlocation("unbound/maps/" + name + ".map.ubd"));
}

GameMap const& rollingHills() {
    static GameMap const k_map = loadRunfileMap("ubdev_rolling_hills");
    return k_map;
}

GameMap const& dangerousCrossing() {
    static GameMap const k_map = loadRunfileMap("dangerous_crossing_t2");
    return k_map;
}

std::string backendName(OffscreenBackend backend) {
    return backend == OffscreenBackend::k_3d ? "3d" : "2d";
}

std::unique_ptr<OffscreenRenderer> boot(GameMap const& map, OffscreenBackend backend) {
    return OffscreenRenderer::create("renderer_map_swap_test", map, k_width, k_height, backend);
}

// The two frames every comparison takes: playing and map select, default HUD and palette.
std::vector<FrameScene> comparedScenes() {
    FrameScene playing;
    FrameScene map_select;
    map_select.app_mode = AppMode::k_birds_eye_select_spawn;
    return {playing, map_select};
}

ScreenshotPtr shoot(Renderer& renderer, FrameScene const& scene) {
    renderer.requestScreenshot();
    renderer.beginFrame();
    renderer.drawFrame(scene, HudState{}, ColorPalette{});
    return renderer.takeScreenshot();
}

std::vector<ScreenshotPtr> shootAll(Renderer& renderer) {
    std::vector<ScreenshotPtr> shots;
    for (FrameScene const& scene : comparedScenes()) shots.push_back(shoot(renderer, scene));
    return shots;
}

void runAllStages(Renderer& renderer, GameMap const& map) {
    for (RendererMapStage const& stage : renderer.mapStages(map)) stage.run();
}

// ISSUE 26-11-30-11 Map swap test: no per-session state exists before the release
void expectSameShots(std::vector<ScreenshotPtr> const& fresh,
                     std::vector<ScreenshotPtr> const& swapped) {
    ASSERT_EQ(fresh.size(), swapped.size());
    for (std::size_t i = 0; i < fresh.size(); ++i) {
        SCOPED_TRACE("frame " + std::to_string(i));
        ASSERT_NE(fresh[i], nullptr);
        ASSERT_NE(swapped[i], nullptr);
        EXPECT_EQ(fresh[i]->width, swapped[i]->width);
        EXPECT_EQ(fresh[i]->height, swapped[i]->height);
        EXPECT_TRUE(fresh[i]->data == swapped[i]->data) << "pixels differ";
    }
}

// The fresh renderer's shots on `map`, or an empty list when the boot failed.
std::vector<ScreenshotPtr> freshShots(GameMap const& map, OffscreenBackend backend) {
    std::unique_ptr<OffscreenRenderer> const offscreen = boot(map, backend);
    if (offscreen == nullptr) return {};
    // Warm-up frame: ImGui hides auto-resize HUD windows on a context's first frame, and the
    // swapped side has drawn one frame already, so both sides need the same ImGui history.
    offscreen->renderer().beginFrame();
    offscreen->renderer().drawFrame(FrameScene{}, HudState{}, ColorPalette{});
    return shootAll(offscreen->renderer());
}

constexpr OffscreenBackend k_backends[] = {OffscreenBackend::k_3d, OffscreenBackend::k_2d};

TEST(RendererMapSwapTest, StageNamesAreNonEmptyDistinctStableAndMatchTheStages) {
    for (OffscreenBackend const backend : k_backends) {
        SCOPED_TRACE(backendName(backend));
        std::unique_ptr<OffscreenRenderer> const offscreen = boot(rollingHills(), backend);
        if (offscreen == nullptr) GTEST_SKIP() << "no display/GPU for the offscreen renderer";
        Renderer& renderer = offscreen->renderer();

        std::vector<std::string_view> const names = renderer.mapStageNames();
        ASSERT_FALSE(names.empty());
        std::set<std::string_view> const distinct(names.begin(), names.end());
        EXPECT_EQ(distinct.size(), names.size());
        for (std::string_view const name : names) EXPECT_FALSE(name.empty());
        EXPECT_EQ(renderer.mapStageNames(), names);

        renderer.releaseMap();
        std::vector<RendererMapStage> const stages = renderer.mapStages(dangerousCrossing());
        ASSERT_EQ(stages.size(), names.size());
        for (std::size_t i = 0; i < stages.size(); ++i) EXPECT_EQ(stages[i].name, names[i]);
    }
}

// The main relation: releasing map A and running every stage of B draws exactly as a renderer
// freshly created on B, in both directions between a sun map and a sunless one.
TEST(RendererMapSwapTest, SwappingOntoAMapDrawsExactlyAsAFreshRendererOnIt) {
    struct Pair {
        GameMap const* from;
        GameMap const* to;
        char const* label;
    };
    Pair const pairs[] = {{&rollingHills(), &dangerousCrossing(), "rolling_hills -> crossing"},
                          {&dangerousCrossing(), &rollingHills(), "crossing -> rolling_hills"}};
    for (OffscreenBackend const backend : k_backends) {
        for (Pair const& pair : pairs) {
            SCOPED_TRACE(backendName(backend) + " " + pair.label);
            std::vector<ScreenshotPtr> const fresh = freshShots(*pair.to, backend);
            if (fresh.empty()) GTEST_SKIP() << "no display/GPU for the offscreen renderer";

            std::unique_ptr<OffscreenRenderer> const offscreen = boot(*pair.from, backend);
            ASSERT_NE(offscreen, nullptr);
            Renderer& renderer = offscreen->renderer();
            renderer.beginFrame();
            renderer.drawFrame(FrameScene{}, HudState{}, ColorPalette{});
            renderer.releaseMap();
            runAllStages(renderer, *pair.to);
            expectSameShots(fresh, shootAll(renderer));
        }
    }
}

TEST(RendererMapSwapTest, ReleasingTwiceThenRunningTheStagesStillDrawsAsFresh) {
    for (OffscreenBackend const backend : k_backends) {
        SCOPED_TRACE(backendName(backend));
        std::vector<ScreenshotPtr> const fresh = freshShots(rollingHills(), backend);
        if (fresh.empty()) GTEST_SKIP() << "no display/GPU for the offscreen renderer";

        std::unique_ptr<OffscreenRenderer> const offscreen = boot(dangerousCrossing(), backend);
        ASSERT_NE(offscreen, nullptr);
        Renderer& renderer = offscreen->renderer();
        // Warm-up frame: the same ImGui history as freshShots (auto-resize windows hide on frame
        // 1).
        renderer.beginFrame();
        renderer.drawFrame(FrameScene{}, HudState{}, ColorPalette{});
        renderer.releaseMap();
        renderer.releaseMap();
        runAllStages(renderer, rollingHills());
        expectSameShots(fresh, shootAll(renderer));
    }
}

// A mapless renderer allows beginFrame + drawLoadingFrame, repeatedly.
TEST(RendererMapSwapTest, AMaplessRendererDrawsLoadingFramesRepeatedly) {
    for (OffscreenBackend const backend : k_backends) {
        SCOPED_TRACE(backendName(backend));
        std::unique_ptr<OffscreenRenderer> const offscreen = boot(rollingHills(), backend);
        if (offscreen == nullptr) GTEST_SKIP() << "no display/GPU for the offscreen renderer";
        Renderer& renderer = offscreen->renderer();
        renderer.releaseMap();
        for (int i = 0; i < 3; ++i) {
            renderer.beginFrame();
            renderer.drawLoadingFrame();
        }
        EXPECT_EQ(renderer.takeScreenshot(), nullptr);
    }
}

// A loading frame never services a screenshot request; the next drawFrame does.
TEST(RendererMapSwapTest, ALoadingFrameLeavesTheScreenshotRequestForTheNextDrawFrame) {
    for (OffscreenBackend const backend : k_backends) {
        SCOPED_TRACE(backendName(backend));
        std::unique_ptr<OffscreenRenderer> const offscreen = boot(rollingHills(), backend);
        if (offscreen == nullptr) GTEST_SKIP() << "no display/GPU for the offscreen renderer";
        Renderer& renderer = offscreen->renderer();
        renderer.requestScreenshot();
        renderer.beginFrame();
        renderer.drawLoadingFrame();
        EXPECT_EQ(renderer.takeScreenshot(), nullptr);
        renderer.beginFrame();
        renderer.drawFrame(FrameScene{}, HudState{}, ColorPalette{});
        EXPECT_NE(renderer.takeScreenshot(), nullptr);
    }
}

// The same across a swap: a request made while mapless survives the loading frames and the
// stages, and the first drawFrame on the new map services it.
TEST(RendererMapSwapTest, ARequestMadeWhileMaplessIsServicedByTheFirstFrameOnTheNewMap) {
    for (OffscreenBackend const backend : k_backends) {
        SCOPED_TRACE(backendName(backend));
        std::unique_ptr<OffscreenRenderer> const offscreen = boot(rollingHills(), backend);
        if (offscreen == nullptr) GTEST_SKIP() << "no display/GPU for the offscreen renderer";
        Renderer& renderer = offscreen->renderer();
        renderer.releaseMap();
        renderer.requestScreenshot();
        renderer.beginFrame();
        renderer.drawLoadingFrame();
        EXPECT_EQ(renderer.takeScreenshot(), nullptr);
        runAllStages(renderer, dangerousCrossing());
        renderer.beginFrame();
        renderer.drawFrame(FrameScene{}, HudState{}, ColorPalette{});
        EXPECT_NE(renderer.takeScreenshot(), nullptr);
    }
}

}  // namespace
}  // namespace unbound::app
