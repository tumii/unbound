#include "src/unbound/app/sim_input_gate.hpp"

#include "gtest/gtest.h"

namespace unbound::app {
namespace {

TEST(SimInputLiveTest, PlayingWithNoModalAndNoCountdownIsLive) {
    EXPECT_TRUE(simInputLive(AppMode::k_playing, /*spawn_countdown_active=*/false,
                             /*config_menu_open=*/false, /*chat_input_open=*/false,
                             /*loadout_screen_open=*/false));
}

TEST(SimInputLiveTest, MapScreenIsNeverLiveRegardlessOfModals) {
    EXPECT_FALSE(simInputLive(AppMode::k_birds_eye_select_spawn,
                              /*spawn_countdown_active=*/false, /*config_menu_open=*/false,
                              /*chat_input_open=*/false, /*loadout_screen_open=*/false));
    EXPECT_FALSE(simInputLive(AppMode::k_birds_eye_select_direction,
                              /*spawn_countdown_active=*/false, /*config_menu_open=*/false,
                              /*chat_input_open=*/false, /*loadout_screen_open=*/false));
}

TEST(SimInputLiveTest, SpawnCountdownIsNotLiveEvenThoughAppModeReadsPlaying) {
    // The 3D countdown preview keeps app_mode == k_playing so it can own the
    // frame, but there is no body yet -- a click here must not reach the sim.
    EXPECT_FALSE(simInputLive(AppMode::k_playing, /*spawn_countdown_active=*/true,
                              /*config_menu_open=*/false, /*chat_input_open=*/false,
                              /*loadout_screen_open=*/false));
}

TEST(SimInputLiveTest, ConfigMenuOpenIsNotLive) {
    EXPECT_FALSE(simInputLive(AppMode::k_playing, /*spawn_countdown_active=*/false,
                              /*config_menu_open=*/true, /*chat_input_open=*/false,
                              /*loadout_screen_open=*/false));
}

TEST(SimInputLiveTest, ChatInputOpenIsNotLive) {
    EXPECT_FALSE(simInputLive(AppMode::k_playing, /*spawn_countdown_active=*/false,
                              /*config_menu_open=*/false, /*chat_input_open=*/true,
                              /*loadout_screen_open=*/false));
}

TEST(SimInputLiveTest, LoadoutScreenOpenIsNotLiveRegardlessOfAppMode) {
    EXPECT_FALSE(simInputLive(AppMode::k_playing, /*spawn_countdown_active=*/false,
                              /*config_menu_open=*/false, /*chat_input_open=*/false,
                              /*loadout_screen_open=*/true));
    EXPECT_FALSE(simInputLive(AppMode::k_birds_eye_select_spawn,
                              /*spawn_countdown_active=*/false, /*config_menu_open=*/false,
                              /*chat_input_open=*/false, /*loadout_screen_open=*/true));
}

TEST(SimInputLiveTest, MapScreenWithCountdownAndModalsStillNotLive) {
    EXPECT_FALSE(simInputLive(AppMode::k_birds_eye_select_spawn,
                              /*spawn_countdown_active=*/true, /*config_menu_open=*/true,
                              /*chat_input_open=*/true, /*loadout_screen_open=*/true));
}

}  // namespace
}  // namespace unbound::app
