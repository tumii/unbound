#include "src/unbound/app/tutorial_shell.hpp"

#include <gtest/gtest.h>

#include <optional>
#include <string>

#include "src/unbound/app/session_view.hpp"
#include "src/unbound/app/tutorial_channels.hpp"
#include "src/unbound/ui/tutorial_view.hpp"

// tutorial_shell.hpp's own Doxygen: TutorialShell::update's four independent, monotonic one-shot
// latches (name dialog confirm, key-picker open, key-walkthrough-finished save, completion
// write), the "no action ever fires outside the tutorial" rule, and appState()'s own mirror of the
// latched name/keys-configured state plus the last update call's view/key_names.
namespace unbound::app {
namespace {

bool allFalse(TutorialShellActions const& actions) {
    return !actions.install_player_config.has_value() && !actions.open_key_picker &&
           !actions.save_keys && !actions.write_completion;
}

SessionView activeTutorialView() {
    SessionView view;
    view.tutorial = ui::TutorialView{};  // active, awaiting the name, not yet keys/completed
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
    events.key_walkthrough_finished = true;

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

TEST(TutorialShellTest, OpenKeyPickerFiresOnceOnTheRisingEdgeOfAwaitingKeys) {
    TutorialShell shell;
    SessionView view = activeTutorialView();

    view.tutorial->awaiting_keys = true;
    EXPECT_TRUE(shell.update(view, ShellEvents{}).open_key_picker);

    // Still true the next call -- the latch has already tripped.
    EXPECT_FALSE(shell.update(view, ShellEvents{}).open_key_picker);

    // Even if awaiting_keys later drops and rises again, the one-shot latch never re-fires.
    view.tutorial->awaiting_keys = false;
    EXPECT_FALSE(shell.update(view, ShellEvents{}).open_key_picker);
    view.tutorial->awaiting_keys = true;
    EXPECT_FALSE(shell.update(view, ShellEvents{}).open_key_picker);
}

TEST(TutorialShellTest, SaveKeysFiresOnceWhenTheKeyWalkthroughFinishes) {
    TutorialShell shell;
    SessionView const view = activeTutorialView();

    ShellEvents finished;
    finished.key_walkthrough_finished = true;
    TutorialShellActions const first = shell.update(view, finished);
    EXPECT_TRUE(first.save_keys);
    EXPECT_TRUE(shell.appState().keys_configured);

    TutorialShellActions const second = shell.update(view, finished);
    EXPECT_FALSE(second.save_keys) << "the latch must not re-fire on a later frame";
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

// The four latches are independent: tripping one must not trip -- or block -- any other.
TEST(TutorialShellTest, TheFourLatchesFireIndependently) {
    TutorialShell shell;
    SessionView view = activeTutorialView();

    ShellEvents named;
    named.name_confirmed = NameDialogResult{"Alice", {}, {}};
    TutorialShellActions const name_only = shell.update(view, named);
    EXPECT_TRUE(name_only.install_player_config.has_value());
    EXPECT_FALSE(name_only.open_key_picker);
    EXPECT_FALSE(name_only.save_keys);
    EXPECT_FALSE(name_only.write_completion);

    view.tutorial->awaiting_keys = true;
    view.tutorial->completed = true;
    ShellEvents finished;
    finished.key_walkthrough_finished = true;
    TutorialShellActions const rest = shell.update(view, finished);
    EXPECT_FALSE(rest.install_player_config.has_value())
        << "already latched, must not re-fire alongside the rest";
    EXPECT_TRUE(rest.open_key_picker);
    EXPECT_TRUE(rest.save_keys);
    EXPECT_TRUE(rest.write_completion);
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

}  // namespace
}  // namespace unbound::app
