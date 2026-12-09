#include "src/unbound/render/crosshair_gate.hpp"

#include <gtest/gtest.h>

#include <utility>

#include "src/unbound/render/renderer_api.hpp"

namespace unbound::render {
namespace {

FrameScene egoScene(ViewMode view_mode) {
    FrameScene scene{};
    scene.view_mode = view_mode;
    scene.ego_has_body = true;
    return scene;
}

FrameScene followScene(bool first_person) {
    FrameScene scene{};
    scene.ego_has_body = false;
    scene.follow_active = true;
    scene.follow_first_person = first_person;
    return scene;
}

TEST(AimHudGates3d, EgoMouselookViewsShowBoth) {
    for (ViewMode const mode : {ViewMode::k_first, ViewMode::k_third}) {
        AimHudGates const gates = aimHudGates3d(egoScene(mode), false, true);
        EXPECT_TRUE(gates.aim_hud);
        EXPECT_TRUE(gates.crosshair_hud);
    }
}

TEST(AimHudGates3d, SideViewHidesBoth) {
    AimHudGates const gates = aimHudGates3d(egoScene(ViewMode::k_side), false, true);
    EXPECT_FALSE(gates.aim_hud);
    EXPECT_FALSE(gates.crosshair_hud);
}

TEST(AimHudGates3d, FreeCameraHidesBoth) {
    FrameScene scene = egoScene(ViewMode::k_first);
    scene.fly_active = true;
    AimHudGates const gates = aimHudGates3d(scene, false, true);
    EXPECT_FALSE(gates.aim_hud);
    EXPECT_FALSE(gates.crosshair_hud);
}

TEST(AimHudGates3d, NoBodyHidesBoth) {
    FrameScene scene = egoScene(ViewMode::k_first);
    scene.ego_has_body = false;
    AimHudGates const gates = aimHudGates3d(scene, false, true);
    EXPECT_FALSE(gates.aim_hud);
    EXPECT_FALSE(gates.crosshair_hud);
}

TEST(AimHudGates3d, HiddenOverlaysOrMapSelectHideBoth) {
    for (FrameScene const& scene : {egoScene(ViewMode::k_first), followScene(true)}) {
        for (auto const [hidden, playing] : {std::pair{true, true}, std::pair{false, false}}) {
            AimHudGates const gates = aimHudGates3d(scene, hidden, playing);
            EXPECT_FALSE(gates.aim_hud);
            EXPECT_FALSE(gates.crosshair_hud);
        }
    }
}

TEST(AimHudGates3d, FirstPersonFollowShowsOnlyTheCrosshair) {
    AimHudGates const gates = aimHudGates3d(followScene(true), false, true);
    EXPECT_FALSE(gates.aim_hud);
    EXPECT_TRUE(gates.crosshair_hud);
}

TEST(AimHudGates3d, FirstPersonFollowShowsTheCrosshairWhateverTheViewMode) {
    FrameScene scene = followScene(true);
    scene.view_mode = ViewMode::k_side;
    EXPECT_TRUE(aimHudGates3d(scene, false, true).crosshair_hud);
}

TEST(AimHudGates3d, ThirdPersonFollowHidesBoth) {
    AimHudGates const gates = aimHudGates3d(followScene(false), false, true);
    EXPECT_FALSE(gates.aim_hud);
    EXPECT_FALSE(gates.crosshair_hud);
}

TEST(AimHudGates2d, EgoWithBodyShowsBothInEveryViewMode) {
    for (ViewMode const mode : {ViewMode::k_side, ViewMode::k_first, ViewMode::k_third}) {
        FrameScene scene = egoScene(mode);
        scene.fly_active = true;
        AimHudGates const gates = aimHudGates2d(scene, false, true);
        EXPECT_TRUE(gates.aim_hud);
        EXPECT_TRUE(gates.crosshair_hud);
    }
}

TEST(AimHudGates2d, NoBodyHiddenOverlaysOrMapSelectHideBoth) {
    EXPECT_FALSE(aimHudGates2d(followScene(true), false, true).crosshair_hud);
    EXPECT_FALSE(aimHudGates2d(egoScene(ViewMode::k_side), true, true).crosshair_hud);
    EXPECT_FALSE(aimHudGates2d(egoScene(ViewMode::k_side), false, false).crosshair_hud);
    EXPECT_FALSE(aimHudGates2d(followScene(true), false, true).aim_hud);
}

}  // namespace
}  // namespace unbound::render
