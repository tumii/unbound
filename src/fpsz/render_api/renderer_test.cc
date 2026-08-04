#include "src/fpsz/render_api/renderer.hpp"

#include <gtest/gtest.h>

// Regression pin for the spectator-projectile bug: a bodiless spectator
// (ego_has_body == false) still watches the same world as a player. The
// world-state gate must key off app_mode alone, never ego_has_body -- both
// render backends share sceneShowsWorldState() so this single assertion
// covers both.
namespace {

TEST(SceneShowsWorldStateTest, DrawsTheWorldWhilePlayingRegardlessOfEgoBody) {
    fpsz::FrameScene scene;
    scene.app_mode = fpsz::AppMode::k_playing;

    scene.ego_has_body = true;
    EXPECT_TRUE(fpsz::sceneShowsWorldState(scene));

    // The spectator case: no body, possibly free-flying or following --
    // projectiles/explosions/other agents must still render.
    scene.ego_has_body = false;
    EXPECT_TRUE(fpsz::sceneShowsWorldState(scene));
}

TEST(SceneShowsWorldStateTest, HidesTheWorldOutsideGameplay) {
    fpsz::FrameScene scene;
    scene.ego_has_body = true;  // must not matter either way
    scene.app_mode = fpsz::AppMode::k_birds_eye_select_spawn;
    EXPECT_FALSE(fpsz::sceneShowsWorldState(scene));

    scene.app_mode = fpsz::AppMode::k_birds_eye_select_direction;
    EXPECT_FALSE(fpsz::sceneShowsWorldState(scene));
}

}  // namespace
