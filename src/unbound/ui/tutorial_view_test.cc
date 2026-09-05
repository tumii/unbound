#include "src/unbound/ui/tutorial_view.hpp"

#include <gtest/gtest.h>

// ui/tutorial_view.hpp's own pure functions: substituteKeyNames' placeholder grammar and
// capKeyName's table, the same one substituteKeyNames itself uses per its own \brief.
namespace unbound::ui {
namespace {

TutorialKeyNames sampleNames() {
    TutorialKeyNames names;
    names.left = "A";
    names.right = "D";
    names.up = "Space";
    names.down = "Left Ctrl";
    names.jet = "Mouse Left";
    names.fire = "Mouse Right";
    names.slot2 = "2";
    names.slot3 = "3";
    names.respawn = "K";
    names.side_view = "X";
    names.toggle_view = "Z";
    // "unbound" left empty on purpose for the unbound-placeholder test below.
    return names;
}

TEST(SubstituteKeyNamesTest, EveryPlaceholderOnceResolvesToItsOwnBoundName) {
    TutorialKeyNames const names = sampleNames();
    EXPECT_EQ(substituteKeyNames("{left}", names), "A");
    EXPECT_EQ(substituteKeyNames("{right}", names), "D");
    EXPECT_EQ(substituteKeyNames("{up}", names), "Space");
    EXPECT_EQ(substituteKeyNames("{down}", names), "Left Ctrl");
    EXPECT_EQ(substituteKeyNames("{jet}", names), "Mouse Left");
    EXPECT_EQ(substituteKeyNames("{fire}", names), "Mouse Right");
    EXPECT_EQ(substituteKeyNames("{slot2}", names), "2");
    EXPECT_EQ(substituteKeyNames("{slot3}", names), "3");
    EXPECT_EQ(substituteKeyNames("{respawn}", names), "K");
    EXPECT_EQ(substituteKeyNames("{side_view}", names), "X");
    EXPECT_EQ(substituteKeyNames("{toggle_view}", names), "Z");
}

TEST(SubstituteKeyNamesTest, SurroundingTextSurvivesAroundThePlaceholder) {
    TutorialKeyNames const names = sampleNames();
    EXPECT_EQ(substituteKeyNames("Hold {down} and {jet}.", names),
              "Hold Left Ctrl and Mouse Left.");
}

TEST(SubstituteKeyNamesTest, AnUnboundNameSubstitutesTheUnboundPlaceholderText) {
    TutorialKeyNames names = sampleNames();
    names.jet = "";  // unbound
    EXPECT_EQ(substituteKeyNames("Hold {jet} to fly.", names), "Hold (unbound) to fly.");
}

TEST(SubstituteKeyNamesTest, AnUnknownPlaceholderIsLeftVerbatim) {
    TutorialKeyNames const names = sampleNames();
    EXPECT_EQ(substituteKeyNames("{nope}", names), "{nope}");
}

TEST(SubstituteKeyNamesTest, EmptyTextYieldsEmptyText) {
    TutorialKeyNames const names = sampleNames();
    EXPECT_EQ(substituteKeyNames("", names), "");
}

TEST(SubstituteKeyNamesTest, AdjacentPlaceholdersBothResolveWithNothingBetween) {
    TutorialKeyNames const names = sampleNames();
    EXPECT_EQ(substituteKeyNames("{left}{right}", names), "AD");
}

TEST(SubstituteKeyNamesTest, TextWithNoPlaceholdersIsUnchanged) {
    TutorialKeyNames const names = sampleNames();
    EXPECT_EQ(substituteKeyNames("Move around with the arrows.", names),
              "Move around with the arrows.");
}

// -- TutorialView: the default construction already hides melee/arm ---------------------------

// A default-constructed TutorialView is what a caller sees before any director has run (see
// TutorialDirector::view()'s own doc) -- it must already read as "hide both rows" rather than
// only becoming safe once a director's first rebuildView() runs.
TEST(TutorialViewTest, DefaultConstructionHidesBothMeleeAndArm) {
    TutorialView const view;
    EXPECT_TRUE(view.hide_melee);
    EXPECT_TRUE(view.hide_arm);
}

// -- capKeyName: the same table substituteKeyNames uses ---------------------------------------

TEST(CapKeyNameTest, EveryCapResolvesToItsOwnFieldInNames) {
    TutorialKeyNames const names = sampleNames();
    EXPECT_EQ(capKeyName(TutorialCap::k_left, names), names.left);
    EXPECT_EQ(capKeyName(TutorialCap::k_right, names), names.right);
    EXPECT_EQ(capKeyName(TutorialCap::k_up, names), names.up);
    EXPECT_EQ(capKeyName(TutorialCap::k_down, names), names.down);
    EXPECT_EQ(capKeyName(TutorialCap::k_jet, names), names.jet);
    EXPECT_EQ(capKeyName(TutorialCap::k_fire, names), names.fire);
    EXPECT_EQ(capKeyName(TutorialCap::k_slot_2, names), names.slot2);
    EXPECT_EQ(capKeyName(TutorialCap::k_slot_3, names), names.slot3);
    EXPECT_EQ(capKeyName(TutorialCap::k_respawn, names), names.respawn);
    EXPECT_EQ(capKeyName(TutorialCap::k_side_view, names), names.side_view);
    EXPECT_EQ(capKeyName(TutorialCap::k_toggle_view, names), names.toggle_view);
}

TEST(CapKeyNameTest, UnboundCapResolvesToTheEmptyBoundNameNotThePlaceholderText) {
    TutorialKeyNames names = sampleNames();
    names.jet = "";
    // capKeyName resolves the raw bound name (possibly empty); the "(unbound)" text is
    // substituteKeyNames' own placeholder-substitution rule, not capKeyName's.
    EXPECT_EQ(capKeyName(TutorialCap::k_jet, names), "");
}

}  // namespace
}  // namespace unbound::ui
