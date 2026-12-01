/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/sim_input_gate.hpp"

#include "gtest/gtest.h"

namespace unbound::app {
namespace {

TEST(SimInputLiveTest, PlayingWithNoModalIsLive) {
    EXPECT_TRUE(simInputLive(AppMode::k_playing, /*config_menu_open=*/false,
                             /*chat_input_open=*/false, /*loadout_screen_open=*/false,
                             /*tutorial_dialog_open=*/false));
}

TEST(SimInputLiveTest, EveryNonPlayingAppModeIsNotLive) {
    EXPECT_FALSE(simInputLive(AppMode::k_connecting, /*config_menu_open=*/false,
                              /*chat_input_open=*/false, /*loadout_screen_open=*/false,
                              /*tutorial_dialog_open=*/false));
    EXPECT_FALSE(simInputLive(AppMode::k_birds_eye_select_spawn, /*config_menu_open=*/false,
                              /*chat_input_open=*/false, /*loadout_screen_open=*/false,
                              /*tutorial_dialog_open=*/false));
}

TEST(SimInputLiveTest, ConfigMenuOpenIsNotLive) {
    EXPECT_FALSE(simInputLive(AppMode::k_playing, /*config_menu_open=*/true,
                              /*chat_input_open=*/false, /*loadout_screen_open=*/false,
                              /*tutorial_dialog_open=*/false));
}

TEST(SimInputLiveTest, ChatInputOpenIsNotLive) {
    EXPECT_FALSE(simInputLive(AppMode::k_playing, /*config_menu_open=*/false,
                              /*chat_input_open=*/true, /*loadout_screen_open=*/false,
                              /*tutorial_dialog_open=*/false));
}

TEST(SimInputLiveTest, LoadoutScreenOpenIsNotLiveRegardlessOfAppMode) {
    EXPECT_FALSE(simInputLive(AppMode::k_playing, /*config_menu_open=*/false,
                              /*chat_input_open=*/false, /*loadout_screen_open=*/true,
                              /*tutorial_dialog_open=*/false));
    EXPECT_FALSE(simInputLive(AppMode::k_birds_eye_select_spawn, /*config_menu_open=*/false,
                              /*chat_input_open=*/false, /*loadout_screen_open=*/true,
                              /*tutorial_dialog_open=*/false));
}

TEST(SimInputLiveTest, MapScreenWithEveryModalStillNotLive) {
    EXPECT_FALSE(simInputLive(AppMode::k_birds_eye_select_spawn, /*config_menu_open=*/true,
                              /*chat_input_open=*/true, /*loadout_screen_open=*/true,
                              /*tutorial_dialog_open=*/false));
}

TEST(SimInputLiveTest, OnlyATutorialDialogOpenIsNotLive) {
    EXPECT_FALSE(simInputLive(AppMode::k_playing, /*config_menu_open=*/false,
                              /*chat_input_open=*/false, /*loadout_screen_open=*/false,
                              /*tutorial_dialog_open=*/true));
}

}  // namespace
}  // namespace unbound::app
