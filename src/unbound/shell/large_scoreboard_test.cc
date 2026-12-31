/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/large_scoreboard.hpp"

#include <gtest/gtest.h>

#include "src/unbound/render/view_state.hpp"

namespace unbound::shell {
namespace {

TEST(LargeScoreboardTest, ToggleFlipsOpenAndOnlyATabPressSpendsTheTab) {
    for (bool const open : {false, true}) {
        for (bool const spent : {false, true}) {
            LargeScoreboardState by_tab{.open = open, .tab_spent = spent};
            toggleLargeScoreboard(by_tab, true);
            EXPECT_EQ(by_tab.open, !open);
            EXPECT_TRUE(by_tab.tab_spent);

            LargeScoreboardState by_escape{.open = open, .tab_spent = spent};
            toggleLargeScoreboard(by_escape, false);
            EXPECT_EQ(by_escape.open, !open);
            EXPECT_EQ(by_escape.tab_spent, spent);
        }
    }
}

TEST(LargeScoreboardTest, NoGateKeepsTheBoardOpen) {
    for (bool const tab_held : {false, true}) {
        LargeScoreboardState state{.open = true};
        observeLargeScoreboard(state, LargeScoreboardGates{.tab_held = tab_held});
        EXPECT_TRUE(state.open);
    }
}

TEST(LargeScoreboardTest, EachGateAloneClosesTheBoardAndNoneOpensIt) {
    auto const expect_closed = [](LargeScoreboardGates const& gates, int which) {
        for (bool const open : {false, true}) {
            LargeScoreboardState state{.open = open};
            observeLargeScoreboard(state, gates);
            EXPECT_FALSE(state.open) << which;
        }
    };
    for (AppMode const mode : {AppMode::k_connecting, AppMode::k_birds_eye_select_spawn}) {
        expect_closed(LargeScoreboardGates{.app_mode = mode}, static_cast<int>(mode));
    }
    int which = 0;
    for (bool LargeScoreboardGates::* const gate :
         {&LargeScoreboardGates::settings_open, &LargeScoreboardGates::loadout_screen_open,
          &LargeScoreboardGates::tutorial_dialog_open, &LargeScoreboardGates::match_summary_focused,
          &LargeScoreboardGates::highlight_active, &LargeScoreboardGates::summary_arrived}) {
        LargeScoreboardGates gates;
        gates.*gate = true;
        expect_closed(gates, which++);
    }
    LargeScoreboardState closed;
    observeLargeScoreboard(closed, LargeScoreboardGates{});
    EXPECT_FALSE(closed.open);
}

TEST(LargeScoreboardTest, TheSpentTabLastsUntilTabIsLetGo) {
    for (bool const settings_open : {false, true}) {  // also in the frame that closes the board
        LargeScoreboardState state{.open = true, .tab_spent = true};
        LargeScoreboardGates gates{.tab_held = true, .settings_open = settings_open};
        observeLargeScoreboard(state, gates);
        EXPECT_TRUE(state.tab_spent);
        gates.tab_held = false;
        observeLargeScoreboard(state, gates);
        EXPECT_FALSE(state.tab_spent);
        gates.tab_held = true;
        observeLargeScoreboard(state, gates);
        EXPECT_FALSE(state.tab_spent) << "holding Tab spends nothing by itself";
    }
}

}  // namespace
}  // namespace unbound::shell
