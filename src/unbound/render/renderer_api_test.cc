#include "src/unbound/render/renderer_api.hpp"

#include <gtest/gtest.h>

// Regression pin for the spectator-projectile bug: a bodiless spectator
// (ego_has_body == false) still watches the same world as a player. The
// world-state gate must key off app_mode alone, never ego_has_body -- both
// render backends share sceneShowsWorldState() so this single assertion
// covers both.
namespace {

TEST(SceneShowsWorldStateTest, DrawsTheWorldWhilePlayingRegardlessOfEgoBody) {
    unbound::FrameScene scene;
    scene.app_mode = unbound::AppMode::k_playing;

    scene.ego_has_body = true;
    EXPECT_TRUE(unbound::sceneShowsWorldState(scene));

    // The spectator case: no body, possibly free-flying or following --
    // projectiles/explosions/other agents must still render.
    scene.ego_has_body = false;
    EXPECT_TRUE(unbound::sceneShowsWorldState(scene));
}

TEST(SceneShowsWorldStateTest, HidesTheWorldOutsideGameplay) {
    unbound::FrameScene scene;
    scene.ego_has_body = true;  // must not matter either way
    scene.app_mode = unbound::AppMode::k_birds_eye_select_spawn;
    EXPECT_FALSE(unbound::sceneShowsWorldState(scene));

    scene.app_mode = unbound::AppMode::k_birds_eye_select_direction;
    EXPECT_FALSE(unbound::sceneShowsWorldState(scene));
}

// HudState::show_debug_panel defaults to true (view_state.hpp's own doc:
// "the game's own always-on debug window is unaffected") -- tools/scene_viewer
// is the one caller that flips it false by default.
TEST(HudStateTest, ShowDebugPanelDefaultsToTrue) {
    unbound::HudState const hud;
    EXPECT_TRUE(hud.show_debug_panel);
}

}  // namespace
