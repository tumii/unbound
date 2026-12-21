/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/tutorial_front.hpp"

#include <gtest/gtest.h>

#include <array>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/config/config_section.hpp"
#include "src/unbound/config/game_config.hpp"
#include "src/unbound/config/player_set.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/tutorial/app_state.hpp"
#include "src/unbound/tutorial/director.hpp"
#include "src/unbound/tutorial/shell_state.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/gender.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/game/loadout.hpp"

// TutorialFrontEnd::begin's course check and player adoption, and update's name-dialog opening,
// against the real baked maps/ubd_tutorial.map.ubd. Name confirms come only from drawDialogs
// (ImGui) and are not exercised here.
namespace unbound::app {
namespace {

GameMap const& tutorialMap() {
    static GameMap const k_map = loadMap("maps/ubd_tutorial.map.ubd");
    return k_map;
}

// The published view of a tutorial run at k_name: the director's own initial view.
SessionView awaitingNameView() {
    tutorial::TutorialDirector const director{0.0, &tutorialMap()};
    SessionView view;
    view.tutorial = director.view();
    return view;
}

TutorialFrameResult updateOnce(TutorialFrontEnd& front, SessionView const& view) {
    GameConfig config;
    return front.update(view, TutorialFrameFacts{}, ::testing::TempDir(), &config);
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
    (void)front.update(view, facts, ::testing::TempDir(), &config);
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

// -- withNameDialogAnswers ---------------------------------------------------------------------

// A config whose player fields and some non-player fields differ from the schema defaults and
// from the answers below.
GameConfig distinctConfig() {
    GameConfig config;
    config.player_name = "someone";
    config.player_uid = "0123456789abcdef";
    config.player_gender = "female";
    config.window_width = 1777;
    config.map_path = "elsewhere";
    config.tutorial_completed = true;
    return config;
}

TEST(WithNameDialogAnswersTest, WritesTheNameColoursAndGenderAndLeavesEverythingElse) {
    for (Gender const gender : {Gender::k_male, Gender::k_female}) {
        GameConfig const fresh = distinctConfig();
        tutorial::NameDialogResult const chosen{"Ada", {10, 20, 30}, {40, 50, 60}, gender};
        GameConfig const out = withNameDialogAnswers(fresh, chosen);

        EXPECT_EQ(out.player_name, "Ada");
        EXPECT_EQ(out.player_color_r, 10);
        EXPECT_EQ(out.player_color_g, 20);
        EXPECT_EQ(out.player_color_b, 30);
        EXPECT_EQ(out.effect_color_r, 40);
        EXPECT_EQ(out.effect_color_g, 50);
        EXPECT_EQ(out.effect_color_b, 60);
        EXPECT_EQ(out.player_gender, genderName(gender));

        EXPECT_EQ(out.player_uid, fresh.player_uid);
        EXPECT_EQ(out.tutorial_completed, fresh.tutorial_completed);
        EXPECT_EQ(out.window_width, fresh.window_width);
        EXPECT_EQ(out.map_path, fresh.map_path);
        // Every domain but the player's is untouched as a whole, the game domain apart from the
        // gender it holds.
        GameConfig out_with_fresh_gender = out;
        out_with_fresh_gender.player_gender = fresh.player_gender;
        for (ConfigSection const domain : allConfigSections()) {
            if (domain != ConfigSection::k_player) {
                EXPECT_FALSE(domainDiffers(domain, out_with_fresh_gender, fresh))
                    << configSectionName(domain);
            }
        }
    }
}

TEST(WithNameDialogAnswersTest, AMalePickOverwritesAFemaleConfig) {
    GameConfig fresh;
    fresh.player_gender = std::string{genderName(Gender::k_female)};
    tutorial::NameDialogResult const chosen{"Ada", {}, {}, Gender::k_male};
    EXPECT_EQ(withNameDialogAnswers(fresh, chosen).player_gender, genderName(Gender::k_male));
}

// End to end through the entry points the app uses: the shell's install action, then the
// fresh config set it is written into.
TEST(GenderPickTutorialSmokeTest, AFemaleConfirmBecomesAFemaleFreshConfig) {
    tutorial::TutorialShell shell;
    tutorial::ShellEvents events;
    events.name_confirmed =
        tutorial::NameDialogResult{"Ada", {255, 0, 0}, {0, 255, 255}, Gender::k_female};
    tutorial::TutorialShellActions const actions = shell.update(awaitingNameView(), events);
    ASSERT_TRUE(actions.install_player_config.has_value());

    std::string const dir = ::testing::TempDir() + "/gender_pick_tutorial_smoke";
    std::filesystem::remove_all(dir);
    GameConfig const out =
        withNameDialogAnswers(freshPlayerConfig(dir), *actions.install_player_config);
    EXPECT_EQ(genderFromName(out.player_gender), std::optional<Gender>{Gender::k_female});
    EXPECT_EQ(out.player_name, "Ada");
}

}  // namespace
}  // namespace unbound::app
