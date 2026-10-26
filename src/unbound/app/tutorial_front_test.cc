#include "src/unbound/app/tutorial_front.hpp"

#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "src/unbound/app/key_picker.hpp"
#include "src/unbound/config/game_config.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/tutorial/director.hpp"
#include "src/unbound/world/map_data.hpp"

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

}  // namespace
}  // namespace unbound::app
