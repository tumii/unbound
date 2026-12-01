/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/ui/tutorial_view.hpp"

#include <gtest/gtest.h>

#include <cstddef>

// ui/tutorial_view.hpp's own pure functions: substituteKeyNames' placeholder grammar.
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
    names.slot1 = "1";
    names.slot2 = "2";
    names.respawn = "K";
    names.side_view = "X";
    names.toggle_view = "Z";
    names.chat = "Y";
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
    EXPECT_EQ(substituteKeyNames("{slot1}", names), "1");
    EXPECT_EQ(substituteKeyNames("{slot2}", names), "2");
    EXPECT_EQ(substituteKeyNames("{respawn}", names), "K");
    EXPECT_EQ(substituteKeyNames("{side_view}", names), "X");
    EXPECT_EQ(substituteKeyNames("{toggle_view}", names), "Z");
    EXPECT_EQ(substituteKeyNames("{chat}", names), "Y");
}

TEST(SubstituteKeyNamesTest, MeleePlaceholderTakesTheMeleeName) {
    TutorialKeyNames names = sampleNames();
    names.melee = "E";
    EXPECT_EQ(substituteKeyNames("Hit it with {melee}.", names), "Hit it with E.");
}

TEST(SubstituteKeyNamesTest, MapPlaceholderTakesTheMapName) {
    TutorialKeyNames names = sampleNames();
    names.map = "M";
    EXPECT_EQ(substituteKeyNames("Press {map} for the map.", names), "Press M for the map.");
}

TEST(SubstituteKeyNamesTest, LoadoutPlaceholderTakesTheLoadoutName) {
    TutorialKeyNames names = sampleNames();
    names.loadout = "N";
    EXPECT_EQ(substituteKeyNames("Press {loadout} now.", names), "Press N now.");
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

// slot3 is not a placeholder (no phase names it) -- it is just an unknown token, left
// verbatim like any other unrecognised placeholder.
TEST(SubstituteKeyNamesTest, RemovedSlot3PlaceholderIsLeftVerbatim) {
    TutorialKeyNames const names = sampleNames();
    EXPECT_EQ(substituteKeyNames("{slot3}", names), "{slot3}");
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

TEST(TutorialViewTest, DefaultConstructionHidesEnergyAndHealthBarsAndIsNotAwaitingName) {
    TutorialView const view;
    EXPECT_FALSE(view.show_energy_bar);
    EXPECT_FALSE(view.show_health_bars);
    EXPECT_FALSE(view.awaiting_name);
}

// -- tutorialNameFromInput -----------------------------------------------------------------------

TEST(TutorialNameFromInputTest, TrimsSurroundingWhitespace) {
    EXPECT_EQ(tutorialNameFromInput("  Ben "), "Ben");
}

TEST(TutorialNameFromInputTest, DropsControlBytes) {
    // Split into adjacent string literals so `\x01` does not greedily swallow the following
    // hex-digit-looking `e` (a classic C++ escape-sequence gotcha).
    EXPECT_EQ(tutorialNameFromInput("B\x01"
                                    "en\n"),
              "Ben");
}

TEST(TutorialNameFromInputTest, EmptyYieldsNullopt) { EXPECT_FALSE(tutorialNameFromInput("")); }

TEST(TutorialNameFromInputTest, WhitespaceOnlyYieldsNullopt) {
    EXPECT_FALSE(tutorialNameFromInput("   \t  "));
}

TEST(TutorialNameFromInputTest, ControlOnlyYieldsNullopt) {
    EXPECT_FALSE(tutorialNameFromInput("\x01\x02\x1F\x7F"));
}

TEST(TutorialNameFromInputTest, TruncatesToMaxBytes) {
    std::string const forty(40, 'a');
    std::string const expected(32, 'a');
    std::optional<std::string> const name = tutorialNameFromInput(forty);
    ASSERT_TRUE(name.has_value());
    EXPECT_EQ(*name, expected);
}

TEST(TutorialNameFromInputTest, TrailingSpaceAtTheCutIsTrimmedAgain) {
    std::string const input = std::string(31, 'a') + " " + std::string(10, 'b');
    std::optional<std::string> const name = tutorialNameFromInput(input);
    ASSERT_TRUE(name.has_value());
    EXPECT_EQ(*name, std::string(31, 'a'));
}

TEST(TutorialNameFromInputTest, HighBytesPassThroughUntouched) {
    std::string input = "Beno";
    input.push_back(static_cast<char>(0xE9));
    std::optional<std::string> const name = tutorialNameFromInput(input);
    ASSERT_TRUE(name.has_value());
    EXPECT_EQ(*name, input);
}

TEST(SubstituteKeyNamesTest, ForwardPlaceholderTakesTheForwardName) {
    TutorialKeyNames names = sampleNames();
    names.forward = "W";
    EXPECT_EQ(substituteKeyNames("Hold {forward} along it.", names), "Hold W along it.");
}

// tutorialPopupOffersQuit: the course-end popup alone offers a Quit answer.
TEST(TutorialPopupOffersQuitTest, OnlyTheCompletePopupOffersQuit) {
    for (std::size_t k = 0; k < k_tutorial_popup_kind_count; ++k) {
        auto const kind = static_cast<TutorialPopupKind>(k);
        EXPECT_EQ(tutorialPopupOffersQuit(kind), kind == TutorialPopupKind::k_complete) << k;
    }
}

TEST(TutorialPopupKindTest, TheCountMatchesTheEnumeratorsEndingAtComplete) {
    EXPECT_EQ(static_cast<TutorialPopupKind>(k_tutorial_popup_kind_count - 1),
              TutorialPopupKind::k_complete);
}

TEST(SubstituteKeyNamesTest, LaserPlaceholderTakesTheMarkerLaserName) {
    TutorialKeyNames names = sampleNames();
    names.marker_laser = "Mouse Middle";
    EXPECT_EQ(substituteKeyNames("Aim with {laser}.", names), "Aim with Mouse Middle.");
}

TEST(SubstituteKeyNamesTest, AnUnboundLaserSubstitutesTheUnboundPlaceholderText) {
    TutorialKeyNames const names = sampleNames();
    EXPECT_EQ(substituteKeyNames("Aim with {laser}.", names), "Aim with (unbound).");
}

TEST(SubstituteKeyNamesTest, LaserMixedWithAnotherPlaceholderResolvesBoth) {
    TutorialKeyNames names = sampleNames();
    names.marker_laser = "Q";
    EXPECT_EQ(substituteKeyNames("Hold {laser}, then {fire}.", names), "Hold Q, then Mouse Right.");
}

}  // namespace
}  // namespace unbound::ui
