/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/tutorial/shell_state.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <optional>
#include <string>

#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/tutorial/app_state.hpp"
#include "src/unbound/ui/tutorial_view.hpp"
#include "unbound/common/gender.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/game/loadout.hpp"

// shell_state.hpp's own Doxygen: TutorialShell::update's independent, monotonic one-shot
// latches (name dialog confirm, completion write), the "no action ever fires outside the tutorial"
// rule, and appState()'s own mirror of the latched name state plus the last update call's
// view/key_names.
namespace unbound::tutorial {
namespace {

bool allFalse(TutorialShellActions const& actions) {
    return !actions.install_player_config.has_value() && !actions.write_completion;
}

SessionView activeTutorialView() {
    SessionView view;
    view.tutorial = ui::TutorialView{};  // active, awaiting the name, not yet completed
    view.tutorial->awaiting_name = true;
    return view;
}

// TutorialShell::update's own doc: "Returns a default (all-false) TutorialShellActions whenever
// view.tutorial is nullopt (outside the tutorial, no action ever fires)" -- even when the events
// passed in would otherwise trip every latch.
TEST(TutorialShellTest, NoActionEverFiresWhenTheViewHasNoTutorial) {
    TutorialShell shell;
    SessionView view;
    view.tutorial = std::nullopt;

    ShellEvents events;
    events.name_confirmed = NameDialogResult{"Alice", {}, {}};

    EXPECT_TRUE(allFalse(shell.update(view, events)));
}

TEST(TutorialShellTest, NameIsCapturedOnceFromTheFirstAcceptedConfirmAndNeverAgain) {
    TutorialShell shell;
    SessionView const view = activeTutorialView();

    // No confirm yet -- the latch must not fire.
    EXPECT_FALSE(shell.update(view, ShellEvents{}).install_player_config.has_value());

    ShellEvents named;
    named.name_confirmed = NameDialogResult{"Alice", {}, {}};
    TutorialShellActions const captured = shell.update(view, named);
    EXPECT_TRUE(captured.install_player_config.has_value());
    EXPECT_EQ(shell.appState().player_name, "Alice");
    EXPECT_TRUE(shell.appState().name_answered);

    // A second, different accepted name must not re-fire the latch nor change the captured name.
    ShellEvents other_named;
    other_named.name_confirmed = NameDialogResult{"Bob", {}, {}};
    TutorialShellActions const second = shell.update(view, other_named);
    EXPECT_FALSE(second.install_player_config.has_value());
    EXPECT_EQ(shell.appState().player_name, "Alice");
}

TEST(TutorialShellTest, WriteCompletionFiresOnceWhenTheDirectorsViewReportsCompleted) {
    TutorialShell shell;
    SessionView view = activeTutorialView();

    view.tutorial->completed = true;
    TutorialShellActions const first = shell.update(view, ShellEvents{});
    EXPECT_TRUE(first.write_completion);

    TutorialShellActions const second = shell.update(view, ShellEvents{});
    EXPECT_FALSE(second.write_completion) << "the latch must not re-fire on a later frame";
}

// The latches are independent: tripping one must not trip -- or block -- the other.
TEST(TutorialShellTest, TheLatchesFireIndependently) {
    TutorialShell shell;
    SessionView view = activeTutorialView();

    ShellEvents named;
    named.name_confirmed = NameDialogResult{"Alice", {}, {}};
    TutorialShellActions const name_only = shell.update(view, named);
    EXPECT_TRUE(name_only.install_player_config.has_value());
    EXPECT_FALSE(name_only.write_completion);

    view.tutorial->completed = true;
    TutorialShellActions const rest = shell.update(view, ShellEvents{});
    EXPECT_FALSE(rest.install_player_config.has_value())
        << "already latched, must not re-fire alongside the rest";
    EXPECT_TRUE(rest.write_completion);
}

// -- name dialog ------------------------------------------------------------------------------

TEST(TutorialShellNameDialogTest, AnEmptyOrWhitespaceNameIsIgnored) {
    TutorialShell shell;
    SessionView const view = activeTutorialView();
    for (char const* typed : {"", "   ", " \t "}) {
        ShellEvents events;
        events.name_confirmed = NameDialogResult{typed, {1, 2, 3}, {4, 5, 6}};
        EXPECT_TRUE(allFalse(shell.update(view, events))) << '"' << typed << '"';
        EXPECT_FALSE(shell.appState().name_answered) << '"' << typed << '"';
        EXPECT_TRUE(shell.nameDialogOpen()) << '"' << typed << '"';
    }
}

TEST(TutorialShellNameDialogTest, AValidConfirmInstallsTheSanitizedNameAndClampedColoursOnce) {
    TutorialShell shell;
    SessionView const view = activeTutorialView();
    ShellEvents events;
    events.name_confirmed = NameDialogResult{"  Ada \t", {-5, 300, 128}, {256, 0, -1}};

    TutorialShellActions const actions = shell.update(view, events);
    ASSERT_TRUE(actions.install_player_config.has_value());
    EXPECT_EQ(actions.install_player_config->name, *ui::tutorialNameFromInput("  Ada \t"));
    EXPECT_EQ(actions.install_player_config->suit_rgb, (std::array<int, 3>{0, 255, 128}));
    EXPECT_EQ(actions.install_player_config->effect_rgb, (std::array<int, 3>{255, 0, 0}));
    EXPECT_TRUE(shell.appState().name_answered);

    EXPECT_FALSE(shell.update(view, events).install_player_config.has_value());
}

TEST(TutorialShellNameDialogTest, AConfirmWhileNotAwaitingANameIsIgnored) {
    TutorialShell shell;
    SessionView view = activeTutorialView();
    view.tutorial->awaiting_name = false;
    ShellEvents events;
    events.name_confirmed = NameDialogResult{"Ada", {}, {}};
    EXPECT_FALSE(shell.update(view, events).install_player_config.has_value());
    EXPECT_FALSE(shell.appState().name_answered);
}

TEST(TutorialShellNameDialogTest, NameDialogOpenFollowsAwaitingNameUntilAConfirmIsAccepted) {
    TutorialShell shell;
    SessionView view = activeTutorialView();
    shell.update(view, ShellEvents{});
    EXPECT_TRUE(shell.nameDialogOpen());

    view.tutorial->awaiting_name = false;
    shell.update(view, ShellEvents{});
    EXPECT_FALSE(shell.nameDialogOpen());

    view.tutorial->awaiting_name = true;
    shell.update(view, ShellEvents{});
    EXPECT_TRUE(shell.nameDialogOpen());

    // Accepted: closed even though the director has not yet left k_name.
    ShellEvents named;
    named.name_confirmed = NameDialogResult{"Ada", {}, {}};
    shell.update(view, named);
    EXPECT_FALSE(shell.nameDialogOpen());
    shell.update(view, ShellEvents{});
    EXPECT_FALSE(shell.nameDialogOpen());
}

TEST(TutorialShellNameDialogTest, OutsideTheTutorialNoDialogIsOpen) {
    TutorialShell shell;
    SessionView view;
    shell.update(view, ShellEvents{});
    EXPECT_FALSE(shell.nameDialogOpen());
    EXPECT_FALSE(shell.currentPopup().has_value());
    EXPECT_FALSE(shell.dialogOpen());
}

// -- name dialog: gender ---------------------------------------------------------------------

TEST(NameDialogResultTest, GenderDefaultsToMale) {
    EXPECT_EQ(NameDialogResult{}.gender, Gender::k_male);
    NameDialogResult const three{"Ada", {1, 2, 3}, {4, 5, 6}};
    EXPECT_EQ(three.gender, Gender::k_male);
}

TEST(TutorialShellNameDialogTest, AnAcceptedConfirmCarriesThePickedGenderUnchanged) {
    for (Gender const gender : {Gender::k_male, Gender::k_female}) {
        TutorialShell shell;
        ShellEvents events;
        events.name_confirmed = NameDialogResult{"  Ada \t", {-5, 300, 128}, {256, 0, -1}, gender};
        TutorialShellActions const actions = shell.update(activeTutorialView(), events);
        ASSERT_TRUE(actions.install_player_config.has_value()) << genderName(gender);
        EXPECT_EQ(actions.install_player_config->gender, gender);
        EXPECT_EQ(actions.install_player_config->name, *ui::tutorialNameFromInput("  Ada \t"));
        EXPECT_EQ(actions.install_player_config->suit_rgb, (std::array<int, 3>{0, 255, 128}));
        EXPECT_EQ(actions.install_player_config->effect_rgb, (std::array<int, 3>{255, 0, 0}));
    }
}

TEST(TutorialShellNameDialogTest, ARejectedNameYieldsNoActionWhateverTheGender) {
    for (Gender const gender : {Gender::k_male, Gender::k_female}) {
        TutorialShell shell;
        ShellEvents events;
        events.name_confirmed = NameDialogResult{"   ", {1, 2, 3}, {4, 5, 6}, gender};
        EXPECT_TRUE(allFalse(shell.update(activeTutorialView(), events))) << genderName(gender);
    }
}

TEST(TutorialShellNameDialogTest, ASecondConfirmWithTheOtherGenderYieldsNothing) {
    TutorialShell shell;
    SessionView const view = activeTutorialView();
    ShellEvents first;
    first.name_confirmed = NameDialogResult{"Ada", {}, {}, Gender::k_female};
    ASSERT_TRUE(shell.update(view, first).install_player_config.has_value());

    ShellEvents second;
    second.name_confirmed = NameDialogResult{"Ada", {}, {}, Gender::k_male};
    EXPECT_FALSE(shell.update(view, second).install_player_config.has_value());
}

// -- teaching popups ---------------------------------------------------------------------------

SessionView popupView(ui::TutorialPopupKind kind) {
    SessionView view;
    view.tutorial = ui::TutorialView{};
    view.tutorial->popup = ui::TutorialPopup{kind, "title", "body"};
    return view;
}

ShellEvents at(std::int64_t now_ns, bool dismissed = false) {
    ShellEvents events;
    events.now_ns = now_ns;
    events.popup_dismissed = dismissed;
    return events;
}

TEST(TutorialShellPopupTest, APopupIsShownUntilDismissed) {
    TutorialShell shell;
    SessionView const view = popupView(ui::TutorialPopupKind::k_shield);
    std::int64_t const t0 = 5'000'000'000;
    shell.update(view, at(t0));
    ASSERT_TRUE(shell.currentPopup().has_value());
    EXPECT_EQ(shell.currentPopup()->kind, ui::TutorialPopupKind::k_shield);

    std::int64_t const later = t0 + 3 * ui::k_tutorial_popup_min_open_ns;
    shell.update(view, at(later));
    EXPECT_TRUE(shell.currentPopup().has_value());

    shell.update(view, at(later, /*dismissed=*/true));
    EXPECT_FALSE(shell.currentPopup().has_value());
}

TEST(TutorialShellPopupTest, ADismissBeforeTheMinimumOpenTimeIsIgnored) {
    TutorialShell shell;
    SessionView const view = popupView(ui::TutorialPopupKind::k_grenades);
    std::int64_t const t0 = 1'000;
    shell.update(view, at(t0));
    EXPECT_FALSE(shell.popupDismissible());

    shell.update(view, at(t0 + ui::k_tutorial_popup_min_open_ns - 1, /*dismissed=*/true));
    EXPECT_TRUE(shell.currentPopup().has_value());
    EXPECT_FALSE(shell.popupDismissible());

    shell.update(view, at(t0 + ui::k_tutorial_popup_min_open_ns));
    EXPECT_TRUE(shell.popupDismissible());
    shell.update(view, at(t0 + ui::k_tutorial_popup_min_open_ns, /*dismissed=*/true));
    EXPECT_FALSE(shell.currentPopup().has_value());
    EXPECT_FALSE(shell.popupDismissible());
}

TEST(TutorialShellPopupTest, ADismissedKindNeverReturnsButTheOtherKindStillShows) {
    TutorialShell shell;
    SessionView const shield = popupView(ui::TutorialPopupKind::k_shield);
    std::int64_t const t0 = 0;
    shell.update(shield, at(t0));
    shell.update(shield, at(t0 + ui::k_tutorial_popup_min_open_ns, /*dismissed=*/true));
    ASSERT_FALSE(shell.currentPopup().has_value());

    for (int i = 2; i < 6; ++i) {
        shell.update(shield, at(t0 + i * ui::k_tutorial_popup_min_open_ns));
        EXPECT_FALSE(shell.currentPopup().has_value()) << i;
        EXPECT_FALSE(shell.dialogOpen()) << i;
    }

    SessionView const grenades = popupView(ui::TutorialPopupKind::k_grenades);
    shell.update(grenades, at(t0 + 10 * ui::k_tutorial_popup_min_open_ns));
    ASSERT_TRUE(shell.currentPopup().has_value());
    EXPECT_EQ(shell.currentPopup()->kind, ui::TutorialPopupKind::k_grenades);
}

bool dismissedIn(TutorialShell const& shell, ui::TutorialPopupKind kind) {
    return shell.appState().popups_dismissed[static_cast<std::size_t>(kind)];
}

// -- the completion popup's Quit answer ---------------------------------------------------------

ShellEvents quitAt(std::int64_t now_ns, bool dismissed = false) {
    ShellEvents events = at(now_ns, dismissed);
    events.popup_quit = true;
    return events;
}

TEST(TutorialShellQuitTest, AQuitOutsideTheTutorialDoesNothing) {
    TutorialShell shell;
    SessionView view;
    view.tutorial = std::nullopt;
    TutorialShellActions const actions = shell.update(view, quitAt(0));
    EXPECT_FALSE(actions.quit_game);
    EXPECT_TRUE(allFalse(actions));
}

TEST(TutorialShellQuitTest, AQuitBeforeTheMinimumOpenTimeIsIgnored) {
    TutorialShell shell;
    SessionView const view = popupView(ui::TutorialPopupKind::k_complete);
    std::int64_t const t0 = 1'000;
    shell.update(view, at(t0));
    EXPECT_FALSE(shell.update(view, quitAt(t0 + ui::k_tutorial_popup_min_open_ns - 1)).quit_game);
    ASSERT_TRUE(shell.currentPopup().has_value());
    EXPECT_EQ(shell.currentPopup()->kind, ui::TutorialPopupKind::k_complete);
    EXPECT_FALSE(dismissedIn(shell, ui::TutorialPopupKind::k_complete));
}

// Exactly k_tutorial_popup_min_open_ns after first sight counts as dismissible.
TEST(TutorialShellQuitTest, AQuitAtTheMinimumOpenTimeIsTakenOnce) {
    TutorialShell shell;
    SessionView const view = popupView(ui::TutorialPopupKind::k_complete);
    std::int64_t const t0 = 1'000;
    shell.update(view, at(t0));
    EXPECT_TRUE(shell.update(view, quitAt(t0 + ui::k_tutorial_popup_min_open_ns)).quit_game);
    EXPECT_FALSE(shell.currentPopup().has_value());
    EXPECT_TRUE(dismissedIn(shell, ui::TutorialPopupKind::k_complete));
    EXPECT_FALSE(shell.update(view, quitAt(t0 + 2 * ui::k_tutorial_popup_min_open_ns)).quit_game);
}

TEST(TutorialShellQuitTest, AQuitOnAKindThatDoesNotOfferQuitIsIgnored) {
    TutorialShell shell;
    SessionView const view = popupView(ui::TutorialPopupKind::k_shield);
    std::int64_t const t0 = 1'000;
    shell.update(view, at(t0));
    EXPECT_FALSE(shell.update(view, quitAt(t0 + ui::k_tutorial_popup_min_open_ns)).quit_game);
    ASSERT_TRUE(shell.currentPopup().has_value());
    EXPECT_EQ(shell.currentPopup()->kind, ui::TutorialPopupKind::k_shield);
    EXPECT_FALSE(dismissedIn(shell, ui::TutorialPopupKind::k_shield));
}

TEST(TutorialShellQuitTest, QuitAndDismissTogetherQuit) {
    TutorialShell shell;
    SessionView const view = popupView(ui::TutorialPopupKind::k_complete);
    std::int64_t const t0 = 1'000;
    shell.update(view, at(t0));
    TutorialShellActions const actions =
        shell.update(view, quitAt(t0 + ui::k_tutorial_popup_min_open_ns, /*dismissed=*/true));
    EXPECT_TRUE(actions.quit_game);
    EXPECT_FALSE(shell.currentPopup().has_value());
    EXPECT_TRUE(dismissedIn(shell, ui::TutorialPopupKind::k_complete));
}

TEST(TutorialShellQuitTest, ADismissOnTheCompletePopupRoamsOnWithoutQuitting) {
    TutorialShell shell;
    SessionView const view = popupView(ui::TutorialPopupKind::k_complete);
    std::int64_t const t0 = 1'000;
    shell.update(view, at(t0));
    TutorialShellActions const actions =
        shell.update(view, at(t0 + ui::k_tutorial_popup_min_open_ns, /*dismissed=*/true));
    EXPECT_FALSE(actions.quit_game);
    EXPECT_FALSE(shell.currentPopup().has_value());
    EXPECT_TRUE(dismissedIn(shell, ui::TutorialPopupKind::k_complete));
}

// The k_complete popup arrives with the first completed view: the completion is written on that
// first call.
TEST(TutorialShellQuitTest, TheFirstCompletedViewWithTheCompletePopupWritesCompletion) {
    TutorialShell shell;
    SessionView view = popupView(ui::TutorialPopupKind::k_complete);
    view.tutorial->completed = true;
    TutorialShellActions const first = shell.update(view, at(1'000));
    EXPECT_TRUE(first.write_completion);
    EXPECT_FALSE(first.quit_game);
}

// With an earlier popup still queued the first completed view shows that popup; the completion is
// written there, and the later k_complete view does not write it again.
TEST(TutorialShellQuitTest, CompletionIsWrittenBeforeAQueuedPopupGivesWayToTheCompletePopup) {
    TutorialShell shell;
    SessionView queued = popupView(ui::TutorialPopupKind::k_shield);
    queued.tutorial->completed = true;
    EXPECT_TRUE(shell.update(queued, at(1'000)).write_completion);
    SessionView complete = popupView(ui::TutorialPopupKind::k_complete);
    complete.tutorial->completed = true;
    EXPECT_FALSE(
        shell.update(complete, at(1'000 + ui::k_tutorial_popup_min_open_ns)).write_completion);
}

TEST(TutorialShellPopupTest, PopupsDismissedTurnsTrueExactlyWhenADismissIsTaken) {
    TutorialShell shell;
    SessionView const view = popupView(ui::TutorialPopupKind::k_protector);
    std::int64_t const t0 = 2'000;
    shell.update(view, at(t0));
    for (std::size_t k = 0; k < ui::k_tutorial_popup_kind_count; ++k) {
        EXPECT_FALSE(shell.appState().popups_dismissed[k]) << k;
    }

    shell.update(view, at(t0 + ui::k_tutorial_popup_min_open_ns - 1, /*dismissed=*/true));
    EXPECT_FALSE(dismissedIn(shell, ui::TutorialPopupKind::k_protector)) << "ignored dismiss";

    shell.update(view, at(t0 + ui::k_tutorial_popup_min_open_ns, /*dismissed=*/true));
    for (std::size_t k = 0; k < ui::k_tutorial_popup_kind_count; ++k) {
        EXPECT_EQ(shell.appState().popups_dismissed[k],
                  k == static_cast<std::size_t>(ui::TutorialPopupKind::k_protector))
            << k;
    }

    // Stays true while the view keeps reporting it, and after it stops.
    shell.update(view, at(t0 + 2 * ui::k_tutorial_popup_min_open_ns));
    EXPECT_TRUE(dismissedIn(shell, ui::TutorialPopupKind::k_protector));
    EXPECT_FALSE(shell.currentPopup().has_value());
    SessionView empty = view;
    empty.tutorial->popup.reset();
    shell.update(empty, at(t0 + 3 * ui::k_tutorial_popup_min_open_ns));
    EXPECT_TRUE(dismissedIn(shell, ui::TutorialPopupKind::k_protector));
}

void expectOnlyKindDismissed(ui::TutorialPopupKind kind) {
    TutorialShell shell;
    SessionView const view = popupView(kind);
    std::int64_t const t0 = 2'000;
    shell.update(view, at(t0));
    shell.update(view, at(t0 + ui::k_tutorial_popup_min_open_ns, /*dismissed=*/true));
    for (std::size_t k = 0; k < ui::k_tutorial_popup_kind_count; ++k) {
        EXPECT_EQ(shell.appState().popups_dismissed[k], k == static_cast<std::size_t>(kind)) << k;
    }
}

TEST(TutorialShellPopupTest, DismissingAnyKindMarksThatKindOnly) {
    for (std::size_t k = 0; k < ui::k_tutorial_popup_kind_count; ++k) {
        SCOPED_TRACE(k);
        expectOnlyKindDismissed(static_cast<ui::TutorialPopupKind>(k));
    }
}

TEST(TutorialShellPopupTest, EveryKindCanBeShownAndDismissedOnce) {
    TutorialShell shell;
    std::int64_t t = 0;
    for (std::size_t k = 0; k < ui::k_tutorial_popup_kind_count; ++k) {
        auto const kind = static_cast<ui::TutorialPopupKind>(k);
        SessionView const view = popupView(kind);
        shell.update(view, at(t));
        ASSERT_TRUE(shell.currentPopup().has_value()) << k;
        EXPECT_EQ(shell.currentPopup()->kind, kind);
        t += ui::k_tutorial_popup_min_open_ns;
        shell.update(view, at(t, /*dismissed=*/true));
        EXPECT_FALSE(shell.currentPopup().has_value()) << k;
        EXPECT_TRUE(dismissedIn(shell, kind)) << k;
        t += 1;
    }
}

TEST(TutorialShellPopupTest, ANewKindAfterADismissalWaitsItsOwnMinimumOpenTime) {
    TutorialShell shell;
    std::int64_t const t0 = 0;
    SessionView const first = popupView(ui::TutorialPopupKind::k_shock_payload);
    shell.update(first, at(t0));
    shell.update(first, at(t0 + 5 * ui::k_tutorial_popup_min_open_ns, /*dismissed=*/true));
    ASSERT_TRUE(dismissedIn(shell, ui::TutorialPopupKind::k_shock_payload));

    std::int64_t const t1 = t0 + 6 * ui::k_tutorial_popup_min_open_ns;
    SessionView const second = popupView(ui::TutorialPopupKind::k_arm_weapons);
    shell.update(second, at(t1));
    ASSERT_TRUE(shell.currentPopup().has_value());
    EXPECT_EQ(shell.currentPopup()->kind, ui::TutorialPopupKind::k_arm_weapons);
    EXPECT_FALSE(shell.popupDismissible());
    shell.update(second, at(t1 + ui::k_tutorial_popup_min_open_ns - 1, /*dismissed=*/true));
    EXPECT_TRUE(shell.currentPopup().has_value());
    EXPECT_FALSE(dismissedIn(shell, ui::TutorialPopupKind::k_arm_weapons));
    shell.update(second, at(t1 + ui::k_tutorial_popup_min_open_ns, /*dismissed=*/true));
    EXPECT_FALSE(shell.currentPopup().has_value());
    EXPECT_TRUE(dismissedIn(shell, ui::TutorialPopupKind::k_arm_weapons));
}

TEST(TutorialShellPopupTest, DialogOpenIsTheOrOfTheNameDialogAndThePopup) {
    TutorialShell shell;
    SessionView view = activeTutorialView();  // awaiting a name, no popup
    shell.update(view, at(0));
    EXPECT_TRUE(shell.dialogOpen());

    view.tutorial->popup = ui::TutorialPopup{ui::TutorialPopupKind::k_shield, "t", "b"};
    shell.update(view, at(0));
    EXPECT_TRUE(shell.dialogOpen());

    view.tutorial->awaiting_name = false;
    shell.update(view, at(0));
    EXPECT_TRUE(shell.dialogOpen());

    view.tutorial->popup.reset();
    shell.update(view, at(0));
    EXPECT_FALSE(shell.dialogOpen());
}

// appState()'s own doc: mirrors the last update() call's view/key_names verbatim.
TEST(TutorialShellAppStateTest, MirrorsTheLastUpdateCallsViewKindAndKeyNames) {
    TutorialShell shell;
    SessionView const view = activeTutorialView();

    ShellEvents events;
    events.view = TutorialViewKind::k_third;
    events.key_names.left = "A";
    shell.update(view, events);

    EXPECT_EQ(shell.appState().view, TutorialViewKind::k_third);
    EXPECT_EQ(shell.appState().key_names.left, "A");

    ShellEvents later;
    later.view = TutorialViewKind::k_first;
    later.key_names.left = "Q";
    shell.update(view, later);

    EXPECT_EQ(shell.appState().view, TutorialViewKind::k_first);
    EXPECT_EQ(shell.appState().key_names.left, "Q");
}

// -- the loadout screen's visit latch and the loadout mirrors ------------------------------------

// A tutorial view with the loadout gate open.
SessionView loadoutGateView() {
    SessionView view = activeTutorialView();
    view.tutorial->gates.loadout_screen = true;
    return view;
}

ShellEvents loadoutScreen(bool open) {
    ShellEvents events;
    events.loadout_screen_open = open;
    return events;
}

TEST(TutorialShellLoadoutTest, NotVisitedBeforeAnyOpen) {
    TutorialShell shell;
    EXPECT_FALSE(shell.appState().loadout_screen_visited);
    shell.update(loadoutGateView(), loadoutScreen(false));
    shell.update(loadoutGateView(), loadoutScreen(false));
    EXPECT_FALSE(shell.appState().loadout_screen_visited);
}

TEST(TutorialShellLoadoutTest, AnOpenAloneDoesNotLatchTheVisit) {
    TutorialShell shell;
    shell.update(loadoutGateView(), loadoutScreen(true));
    shell.update(loadoutGateView(), loadoutScreen(true));
    EXPECT_FALSE(shell.appState().loadout_screen_visited);
}

TEST(TutorialShellLoadoutTest, TheFirstCloseAfterAnOpenLatchesTheVisitAndItStays) {
    TutorialShell shell;
    shell.update(loadoutGateView(), loadoutScreen(true));
    shell.update(loadoutGateView(), loadoutScreen(false));
    EXPECT_TRUE(shell.appState().loadout_screen_visited);
    shell.update(loadoutGateView(), loadoutScreen(false));
    shell.update(loadoutGateView(), loadoutScreen(true));
    EXPECT_TRUE(shell.appState().loadout_screen_visited);
    shell.update(SessionView{}, loadoutScreen(false));
    EXPECT_TRUE(shell.appState().loadout_screen_visited);
}

TEST(TutorialShellLoadoutTest, AnOpenOutsideTheTutorialDoesNotLatchTheVisit) {
    TutorialShell shell;
    shell.update(SessionView{}, loadoutScreen(true));
    shell.update(loadoutGateView(), loadoutScreen(false));
    EXPECT_FALSE(shell.appState().loadout_screen_visited);
}

TEST(TutorialShellLoadoutTest, AnOpenThenCloseWithTheGateClosedDoesNotLatch) {
    TutorialShell shell;
    shell.update(activeTutorialView(), loadoutScreen(true));
    shell.update(activeTutorialView(), loadoutScreen(false));
    EXPECT_FALSE(shell.appState().loadout_screen_visited);
}

TEST(TutorialShellLoadoutTest, AnOpenSeenWhileTheGateWasClosedNeverCountsForALaterClose) {
    TutorialShell shell;
    shell.update(activeTutorialView(), loadoutScreen(true));
    shell.update(loadoutGateView(), loadoutScreen(false));
    EXPECT_FALSE(shell.appState().loadout_screen_visited);
    shell.update(loadoutGateView(), loadoutScreen(true));
    shell.update(loadoutGateView(), loadoutScreen(false));
    EXPECT_TRUE(shell.appState().loadout_screen_visited);
}

TEST(TutorialShellLoadoutTest, AGateClosedCallForgetsAnEarlierOpen) {
    TutorialShell shell;
    shell.update(loadoutGateView(), loadoutScreen(true));
    shell.update(activeTutorialView(), loadoutScreen(true));
    shell.update(loadoutGateView(), loadoutScreen(false));
    EXPECT_FALSE(shell.appState().loadout_screen_visited);
}

TEST(TutorialShellLoadoutTest, ACompletedTutorialCountsAsTheGateOpen) {
    TutorialShell shell;
    SessionView view = activeTutorialView();
    view.tutorial->awaiting_name = false;
    view.tutorial->completed = true;
    view.tutorial->gates.loadout_screen = false;
    shell.update(view, loadoutScreen(true));
    shell.update(view, loadoutScreen(false));
    EXPECT_TRUE(shell.appState().loadout_screen_visited);
}

TEST(TutorialShellLoadoutTest, MirrorsTheLastUpdatesPickCountAndPendingLoadout) {
    TutorialShell shell;
    ShellEvents events;
    events.loadout_picks = 3;
    events.pending_loadout = defaultLoadout(suit::SuitType::k_heavy);
    shell.update(activeTutorialView(), events);
    EXPECT_EQ(shell.appState().loadout_picks, 3u);
    EXPECT_EQ(shell.appState().pending_loadout.suit, suit::SuitType::k_heavy);
    EXPECT_EQ(shell.appState().pending_loadout.weapons,
              defaultLoadout(suit::SuitType::k_heavy).weapons);

    ShellEvents later;
    later.loadout_picks = 4;
    later.pending_loadout = defaultLoadout(suit::SuitType::k_medium);
    shell.update(SessionView{}, later);  // outside the tutorial too
    EXPECT_EQ(shell.appState().loadout_picks, 4u);
    EXPECT_EQ(shell.appState().pending_loadout.suit, suit::SuitType::k_medium);
}

// -- adoptPlayer ------------------------------------------------------------------------------

TEST(TutorialShellAdoptPlayerTest, AdoptedNameClosesTheDialogOnAnAwaitingNameView) {
    TutorialShell shell;
    shell.adoptPlayer("Wizard Name");
    shell.update(activeTutorialView(), ShellEvents{});
    EXPECT_FALSE(shell.nameDialogOpen());
}

TEST(TutorialShellAdoptPlayerTest, AdoptBeforeAndAfterFirstUpdateBothCloseTheDialog) {
    TutorialShell shell;
    shell.update(activeTutorialView(), ShellEvents{});
    ASSERT_TRUE(shell.nameDialogOpen());
    shell.adoptPlayer("Late");
    shell.update(activeTutorialView(), ShellEvents{});
    EXPECT_FALSE(shell.nameDialogOpen());
}

TEST(TutorialShellAdoptPlayerTest, LaterConfirmNeverInstallsAPlayerConfig) {
    TutorialShell shell;
    shell.adoptPlayer("Adopted");
    ShellEvents named;
    named.name_confirmed = NameDialogResult{"Other", {}, {}};
    EXPECT_FALSE(shell.update(activeTutorialView(), named).install_player_config.has_value());
    EXPECT_FALSE(shell.update(activeTutorialView(), named).install_player_config.has_value());
    EXPECT_EQ(shell.appState().player_name, "Adopted");
}

TEST(TutorialShellAdoptPlayerTest, AppStateCarriesTheVerbatimNameAndNameAnswered) {
    TutorialShell shell;
    shell.adoptPlayer("  Tumi's  ");
    shell.update(activeTutorialView(), ShellEvents{});
    EXPECT_TRUE(shell.appState().name_answered);
    EXPECT_EQ(shell.appState().player_name, "  Tumi's  ");
}

TEST(TutorialShellAdoptPlayerTest, OtherLatchesStillFireOnceEach) {
    TutorialShell shell;
    shell.adoptPlayer("Adopted");
    SessionView view = activeTutorialView();
    view.tutorial->completed = true;
    TutorialShellActions const first = shell.update(view, ShellEvents{});
    EXPECT_TRUE(first.write_completion);
    TutorialShellActions const second = shell.update(view, ShellEvents{});
    EXPECT_TRUE(allFalse(second));
}

TEST(TutorialShellAdoptPlayerTest, AdoptAfterAnAcceptedConfirmChangesNothing) {
    TutorialShell shell;
    ShellEvents named;
    named.name_confirmed = NameDialogResult{"Alice", {}, {}};
    ASSERT_TRUE(shell.update(activeTutorialView(), named).install_player_config.has_value());
    shell.adoptPlayer("Bob");
    shell.adoptPlayer("Carol");
    EXPECT_EQ(shell.appState().player_name, "Alice");
    EXPECT_TRUE(shell.appState().name_answered);
}

TEST(TutorialShellAdoptPlayerTest, SecondAdoptChangesNothing) {
    TutorialShell shell;
    shell.adoptPlayer("First");
    shell.adoptPlayer("Second");
    EXPECT_EQ(shell.appState().player_name, "First");
}

// appState()'s doc: third_port/third_ports_enabled mirror the last update call.
TEST(TutorialShellAppStateTest, MirrorsTheLastUpdateCallsThirdPortAndEnabledPorts) {
    TutorialShell shell;
    SessionView const view = activeTutorialView();

    ShellEvents events;
    events.view = TutorialViewKind::k_third;
    events.third_port = 2;
    events.third_ports_enabled = {true, false, true};
    shell.update(view, events);
    EXPECT_EQ(shell.appState().third_port, 2);
    EXPECT_EQ(shell.appState().third_ports_enabled, (std::array<bool, 3>{true, false, true}));

    ShellEvents later;
    later.view = TutorialViewKind::k_first;
    later.third_port = 0;
    later.third_ports_enabled = {false, true, false};
    shell.update(view, later);
    EXPECT_EQ(shell.appState().third_port, 0);
    EXPECT_EQ(shell.appState().third_ports_enabled, (std::array<bool, 3>{false, true, false}));
}

}  // namespace
}  // namespace unbound::tutorial
