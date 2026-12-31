/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/mouse_mode.hpp"

#include "gtest/gtest.h"
#include "src/unbound/render/renderer_api.hpp"

namespace unbound::app {
namespace {

// Playing in a mouselook view with nothing open: the mouse is captured.
MouseOwners capturing() {
    MouseOwners owners;
    owners.view_mode = ViewMode::k_third;
    return owners;
}

TEST(WantsRelativeMouseTest, PlayingSideViewWithNothingActiveReleases) {
    EXPECT_FALSE(wantsRelativeMouse(MouseOwners{}));
}

TEST(WantsRelativeMouseTest, EveryModalReleasesAnOtherwiseCapturingState) {
    bool MouseOwners::* const modals[] = {&MouseOwners::config_menu_open,
                                          &MouseOwners::loadout_screen_open,
                                          &MouseOwners::chat_open,
                                          &MouseOwners::tutorial_dialog_open,
                                          &MouseOwners::match_summary_focused,
                                          &MouseOwners::large_scoreboard_open};
    ASSERT_TRUE(wantsRelativeMouse(capturing()));
    for (bool MouseOwners::* const modal : modals) {
        MouseOwners owners = capturing();
        owners.fly_active = true;
        owners.spectator_look_held = true;
        owners.*modal = true;
        EXPECT_FALSE(wantsRelativeMouse(owners));
    }
}

TEST(WantsRelativeMouseTest, TheLargeScoreboardReleasesEveryViewAndASpectatorsLook) {
    for (ViewMode const view : {ViewMode::k_side, ViewMode::k_first, ViewMode::k_third}) {
        MouseOwners player;
        player.view_mode = view;
        player.large_scoreboard_open = true;
        EXPECT_FALSE(wantsRelativeMouse(player));

        MouseOwners spectator;
        spectator.view_mode = view;
        spectator.spectating = true;
        spectator.spectator_look_held = true;
        ASSERT_TRUE(wantsRelativeMouse(spectator));
        spectator.large_scoreboard_open = true;
        EXPECT_FALSE(wantsRelativeMouse(spectator));
    }
}

TEST(WantsRelativeMouseTest, EveryNonPlayingModeReleasesAnOtherwiseCapturingState) {
    for (AppMode const mode : {AppMode::k_connecting, AppMode::k_birds_eye_select_spawn}) {
        MouseOwners owners = capturing();
        owners.fly_active = true;
        owners.spectator_look_held = true;
        owners.app_mode = mode;
        EXPECT_FALSE(wantsRelativeMouse(owners));
    }
}

TEST(WantsRelativeMouseTest, MouselookViewsCaptureWhilePlaying) {
    MouseOwners owners;
    owners.view_mode = ViewMode::k_third;
    EXPECT_TRUE(wantsRelativeMouse(owners));
    owners.view_mode = ViewMode::k_first;
    EXPECT_TRUE(wantsRelativeMouse(owners));
}

TEST(WantsRelativeMouseTest, FlyCameraCapturesInSideView) {
    MouseOwners owners;
    owners.fly_active = true;
    EXPECT_TRUE(wantsRelativeMouse(owners));
}

TEST(WantsRelativeMouseTest, SpectatorLookHeldCapturesInSideView) {
    MouseOwners owners;
    owners.spectating = true;
    owners.spectator_look_held = true;
    EXPECT_TRUE(wantsRelativeMouse(owners));
}

TEST(WantsRelativeMouseTest, SpectatorWithoutLookHeldReleasesInEveryView) {
    for (ViewMode const view : {ViewMode::k_side, ViewMode::k_first, ViewMode::k_third}) {
        MouseOwners owners;
        owners.spectating = true;
        owners.view_mode = view;
        EXPECT_FALSE(wantsRelativeMouse(owners));
        owners.fly_active = true;  // a spectator's free fly keeps the cursor too
        EXPECT_FALSE(wantsRelativeMouse(owners));
    }
}

}  // namespace
}  // namespace unbound::app
