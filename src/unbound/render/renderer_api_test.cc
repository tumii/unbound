/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/renderer_api.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <optional>

#include "src/unbound/world/color_palette.hpp"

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

    scene.app_mode = unbound::AppMode::k_connecting;
    EXPECT_FALSE(unbound::sceneShowsWorldState(scene));
}

// HudState::show_debug_panel defaults to true (view_state.hpp's own doc:
// "the game's own always-on debug window is unaffected") -- tools/scene_viewer
// is the one caller that flips it false by default.
TEST(HudStateTest, ShowDebugPanelDefaultsToTrue) {
    unbound::HudState const hud;
    EXPECT_TRUE(hud.show_debug_panel);
}

// overview/overview_terrain default to nullptr ("no minimap this frame" / "draws without
// terrain") and world_hud defaults to false, per HudState's own field docs.
TEST(HudStateTest, OverviewFieldsDefaultToNullAndWorldHudDefaultsToFalse) {
    unbound::HudState const hud;
    EXPECT_EQ(hud.overview, nullptr);
    EXPECT_EQ(hud.overview_terrain, nullptr);
    EXPECT_FALSE(hud.world_hud);
}

// -- sceneAgentColors: ego, listed agent, absent id (team palette fallback) --

bool sameRenderColor(unbound::RenderColor a, unbound::RenderColor b) {
    return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a;
}

bool sameRoles(unbound::RenderAgentColors const& a, unbound::RenderAgentColors const& b) {
    return sameRenderColor(a.team, b.team) && sameRenderColor(a.player, b.player) &&
           sameRenderColor(a.effect, b.effect);
}

unbound::RenderAgentColors marked(float v) {
    return unbound::RenderAgentColors{unbound::RenderColor{v, 0.f, 0.f, 1.f},
                                      unbound::RenderColor{0.f, v, 0.f, 1.f},
                                      unbound::RenderColor{0.f, 0.f, v, 1.f}};
}

unbound::FrameScene sceneWithEgoAndOneAgent() {
    unbound::FrameScene scene;
    scene.ego_has_body = true;
    scene.ego.spawn.agent_id = 5;
    scene.ego_colors = marked(0.1f);
    unbound::RenderAgent other;
    other.state.spawn.agent_id = 6;
    other.colors = marked(0.2f);
    scene.agents.push_back(other);
    return scene;
}

TEST(SceneAgentColorsTest, TheEgoTakesTheEgoColours) {
    unbound::FrameScene const scene = sceneWithEgoAndOneAgent();
    EXPECT_TRUE(sameRoles(unbound::sceneAgentColors(scene, unbound::ColorPalette{}, 5, 1),
                          scene.ego_colors));
}

TEST(SceneAgentColorsTest, AListedAgentTakesItsOwnColours) {
    unbound::FrameScene const scene = sceneWithEgoAndOneAgent();
    EXPECT_TRUE(sameRoles(unbound::sceneAgentColors(scene, unbound::ColorPalette{}, 6, 2),
                          scene.agents.front().colors));
}

TEST(SceneAgentColorsTest, AnAbsentIdFallsBackToItsTeamsPaletteTriple) {
    unbound::FrameScene const scene = sceneWithEgoAndOneAgent();
    unbound::ColorPalette const palette;
    for (std::uint8_t team : {std::uint8_t{0}, std::uint8_t{1}, std::uint8_t{2}}) {
        EXPECT_TRUE(sameRoles(unbound::sceneAgentColors(scene, palette, 99, team),
                              unbound::renderAgentColorsOf(unbound::paletteTeam(palette, team))));
    }
}

TEST(SceneAgentColorsTest, ABodilessEgoIdIsStillTheEgo) {
    unbound::FrameScene scene = sceneWithEgoAndOneAgent();
    scene.ego_has_body = false;
    scene.ego.spawn.agent_id = 0;
    unbound::ColorPalette const palette =
        unbound::buildColorPalette(unbound::ColorSettings{}, unbound::ColorViewer{5, 1});
    EXPECT_TRUE(sameRoles(unbound::sceneAgentColors(scene, palette, 5, 1), scene.ego_colors));
}

TEST(SceneAgentColorsTest, IdZeroIsTheEgoWhenItIsTheViewersId) {
    unbound::FrameScene scene = sceneWithEgoAndOneAgent();
    unbound::ColorPalette const palette =
        unbound::buildColorPalette(unbound::ColorSettings{}, unbound::ColorViewer{0, 2});
    for (bool const has_body : {true, false}) {
        scene.ego_has_body = has_body;
        scene.ego.spawn.agent_id = 0;
        EXPECT_TRUE(sameRoles(unbound::sceneAgentColors(scene, palette, 0, 2), scene.ego_colors))
            << has_body;
    }
}

TEST(SceneAgentColorsTest, WithoutAViewerIdABodilessEgoIdIsNotTheEgo) {
    unbound::FrameScene scene = sceneWithEgoAndOneAgent();
    scene.ego_has_body = false;
    unbound::ColorPalette const palette;
    EXPECT_TRUE(sameRoles(unbound::sceneAgentColors(scene, palette, 5, 1),
                          unbound::renderAgentColorsOf(unbound::paletteTeam(palette, 1))));
}

TEST(SceneAgentColorsTest, AListedAgentWithTheViewersIdKeepsItsOwnColours) {
    unbound::FrameScene scene = sceneWithEgoAndOneAgent();
    scene.ego_has_body = false;
    unbound::ColorPalette const palette =
        unbound::buildColorPalette(unbound::ColorSettings{}, unbound::ColorViewer{6, 2});
    EXPECT_TRUE(
        sameRoles(unbound::sceneAgentColors(scene, palette, 6, 2), scene.agents.front().colors));
}

TEST(SceneAgentColorsTest, ANulloptViewerIdNeverClaimsAbsentIdZero) {
    unbound::FrameScene scene = sceneWithEgoAndOneAgent();
    scene.ego_has_body = false;
    scene.ego.spawn.agent_id = 0;
    unbound::ColorPalette const palette =
        unbound::buildColorPalette(unbound::ColorSettings{}, unbound::ColorViewer{std::nullopt, 1});
    EXPECT_TRUE(sameRoles(unbound::sceneAgentColors(scene, palette, 0, 2),
                          unbound::renderAgentColorsOf(unbound::paletteTeam(palette, 2))));
}

TEST(HudOverlaysHiddenTest, HidesForAModalOrAnOverlayFreePictureOnly) {
    unbound::HudState hud;
    EXPECT_FALSE(unbound::hudOverlaysHidden(hud));

    hud.modal_open = true;
    EXPECT_TRUE(unbound::hudOverlaysHidden(hud));

    hud.modal_open = false;
    hud.overlays_hidden = true;
    EXPECT_TRUE(unbound::hudOverlaysHidden(hud));
}

// The drawn tilt aim point keeps the solved aim point's offset from the feet: unchanged when the
// feet are drawn where the tilt was listed, shifted by exactly the feet's drawn displacement.
TEST(BallisticTiltDrawnAimPointTest, FollowsTheDrawnFeetAndKeepsTheOffset) {
    unbound::BallisticTilt tilt;
    tilt.aim_point_mm = {30'000.0, -2'000.0, 150.0};
    tilt.agent_position_mm = {1'000.0, 500.0, 0.0};
    unbound::Vec3d const same = unbound::ballisticTiltDrawnAimPointMm(tilt, tilt.agent_position_mm);
    EXPECT_DOUBLE_EQ(same.x, tilt.aim_point_mm.x);
    EXPECT_DOUBLE_EQ(same.y, tilt.aim_point_mm.y);
    EXPECT_DOUBLE_EQ(same.z, tilt.aim_point_mm.z);
    unbound::Vec3d const moved =
        unbound::ballisticTiltDrawnAimPointMm(tilt, unbound::Vec3d{1'040.0, 470.0, 12.5});
    EXPECT_DOUBLE_EQ(moved.x, 30'040.0);
    EXPECT_DOUBLE_EQ(moved.y, -2'030.0);
    EXPECT_DOUBLE_EQ(moved.z, 162.5);
}

}  // namespace
