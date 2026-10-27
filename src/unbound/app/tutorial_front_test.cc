#include "src/unbound/app/tutorial_front.hpp"

#include <gtest/gtest.h>

#include <array>
#include <string>
#include <vector>

#include "src/unbound/app/key_picker.hpp"
#include "src/unbound/config/game_config.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/tutorial/app_state.hpp"
#include "src/unbound/tutorial/director.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/game/loadout.hpp"

// TutorialFrontEnd::begin's course check and player adoption, and update's name-dialog opening,
// against the real baked maps/tutorial.fpsmap. Name confirms come only from drawDialogs (ImGui) and
// are not exercised here.
namespace unbound::app {
namespace {

GameMap const& tutorialMap() {
    static GameMap const k_map = loadMap("maps/tutorial.fpsmap");
    return k_map;
}

// The published view of a tutorial run at k_name: the director's own initial view.
SessionView awaitingNameView() {
    tutorial::TutorialDirector const director{0.0, &tutorialMap()};
    SessionView view;
    view.tutorial = director.view();
    return view;
}

bool updateOnce(TutorialFrontEnd& front, SessionView const& view) {
    GameConfig config;
    KeyPickerState picker;
    return front.update(view, TutorialFrameFacts{}, ::testing::TempDir(), &config, &picker);
}

TEST(TutorialFrontEndTest, BeginOnAMapWithoutCourseZonesReportsProblems) {
    static GameMap const k_flat = flatFloor();
    TutorialFrontEnd front;
    EXPECT_FALSE(front.begin(&k_flat, "default", "").empty());
}

TEST(TutorialFrontEndTest, BeginOnTheTutorialMapReportsNoProblems) {
    TutorialFrontEnd front;
    EXPECT_TRUE(front.begin(&tutorialMap(), "default", "").empty());
}

TEST(TutorialFrontEndTest, ProtectedActivePlayerOpensTheNameDialogOnAViewAwaitingAName) {
    TutorialFrontEnd front;
    ASSERT_TRUE(front.begin(&tutorialMap(), "default", "").empty());
    SessionView const view = awaitingNameView();
    ASSERT_TRUE(view.tutorial->awaiting_name);
    (void)updateOnce(front, view);
    EXPECT_TRUE(front.dialogOpen());
}

TEST(TutorialFrontEndTest, NonProtectedActivePlayerNeverOpensTheNameDialog) {
    TutorialFrontEnd front;
    ASSERT_TRUE(front.begin(&tutorialMap(), "alice", "Alice").empty());
    SessionView const view = awaitingNameView();
    ASSERT_TRUE(view.tutorial->awaiting_name);
    (void)updateOnce(front, view);
    EXPECT_FALSE(front.dialogOpen());
    (void)updateOnce(front, view);
    EXPECT_FALSE(front.dialogOpen());
}

// update's facts reach the app state publishAppState writes to channels().app_in.
tutorial::TutorialAppState publishedAfter(TutorialFrontEnd& front, SessionView const& view,
                                          TutorialFrameFacts const& facts) {
    GameConfig config;
    KeyPickerState picker;
    (void)front.update(view, facts, ::testing::TempDir(), &config, &picker);
    front.publishAppState();
    return front.channels().app_in->read();
}

SessionView loadoutGateView() {
    SessionView view = awaitingNameView();
    view.tutorial->gates.loadout_screen = true;
    return view;
}

TEST(TutorialFrontEndTest, PickCountAndPendingLoadoutReachThePublishedAppState) {
    TutorialFrontEnd front;
    ASSERT_TRUE(front.begin(&tutorialMap(), "alice", "Alice").empty());
    TutorialFrameFacts facts;
    facts.loadout_picks = 2;
    facts.pending_loadout = defaultLoadout(suit::SuitType::k_heavy);
    tutorial::TutorialAppState const state = publishedAfter(front, loadoutGateView(), facts);
    EXPECT_EQ(state.loadout_picks, 2u);
    EXPECT_EQ(state.pending_loadout.suit, suit::SuitType::k_heavy);
    EXPECT_EQ(state.pending_loadout.weapons, defaultLoadout(suit::SuitType::k_heavy).weapons);
    EXPECT_FALSE(state.loadout_screen_visited);
}

TEST(TutorialFrontEndTest, TheLoadoutScreenOpenThenClosedReachesThePublishedVisit) {
    TutorialFrontEnd front;
    ASSERT_TRUE(front.begin(&tutorialMap(), "alice", "Alice").empty());
    TutorialFrameFacts facts;
    facts.loadout_screen_open = true;
    EXPECT_FALSE(publishedAfter(front, loadoutGateView(), facts).loadout_screen_visited);
    facts.loadout_screen_open = false;
    tutorial::TutorialAppState const state = publishedAfter(front, loadoutGateView(), facts);
    EXPECT_TRUE(state.loadout_screen_visited);
    EXPECT_EQ(state.loadout_picks, 0u);
}

TEST(TutorialFrontEndTest, ThirdPortAndEnabledPortsReachThePublishedAppState) {
    TutorialFrontEnd front;
    ASSERT_TRUE(front.begin(&tutorialMap(), "alice", "Alice").empty());
    TutorialFrameFacts facts;
    facts.view = tutorial::TutorialViewKind::k_third;
    facts.third_port = 3;
    facts.third_ports_enabled = {false, true, true};
    tutorial::TutorialAppState const state = publishedAfter(front, awaitingNameView(), facts);
    EXPECT_EQ(state.third_port, 3);
    EXPECT_EQ(state.third_ports_enabled, (std::array<bool, 3>{false, true, true}));
}

}  // namespace
}  // namespace unbound::app
