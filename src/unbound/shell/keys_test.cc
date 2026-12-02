/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/keys.hpp"

#include <gtest/gtest.h>

#include <optional>

// buttonMask / matches / matchesButton: the SDL-free key vocabulary's queries.
namespace unbound::shell {
namespace {

// -- buttonMask -------------------------------------------------------------

TEST(ButtonMaskTest, NoButtonHasNoMaskBit) { EXPECT_EQ(buttonMask(k_button_none), 0u); }

TEST(ButtonMaskTest, EachButtonSetsBitButtonMinusOne) {
    EXPECT_EQ(buttonMask(k_button_left), 1u << 0u);
    EXPECT_EQ(buttonMask(k_button_middle), 1u << 1u);
    EXPECT_EQ(buttonMask(k_button_right), 1u << 2u);
    EXPECT_EQ(buttonMask(k_button_x1), 1u << 3u);
    EXPECT_EQ(buttonMask(k_button_x2), 1u << 4u);
}

TEST(ButtonMaskTest, ButtonThirtyTwoIsTheTopBit) {
    EXPECT_EQ(buttonMask(MouseButton{32}), 1u << 31u);
}

TEST(ButtonMaskTest, ButtonsAboveThirtyTwoHaveNoMaskBit) {
    static_assert(buttonMask(MouseButton{33}) == 0u);
    static_assert(buttonMask(MouseButton{255}) == 0u);
    EXPECT_EQ(buttonMask(MouseButton{33}), 0u);
    EXPECT_EQ(buttonMask(MouseButton{255}), 0u);
}

TEST(ButtonMaskTest, IsUsableAtCompileTime) {
    static_assert(buttonMask(k_button_right) != 0u);
    SUCCEED();
}

// -- matches ----------------------------------------------------------------

TEST(MatchesTest, EitherSlotMatches) {
    ResolvedKey binding;
    binding.keys = {k_key_f5, k_key_kp_5};
    EXPECT_TRUE(matches(binding, k_key_f5));
    EXPECT_TRUE(matches(binding, k_key_kp_5));
}

TEST(MatchesTest, AKeyInNeitherSlotDoesNotMatch) {
    ResolvedKey binding;
    binding.keys = {k_key_f5, k_key_kp_5};
    EXPECT_FALSE(matches(binding, k_key_f8));
}

TEST(MatchesTest, UnknownKeyNeverMatchesEvenAnUnboundSlot) {
    ResolvedKey binding;
    binding.keys = {k_key_escape, k_key_unknown};
    EXPECT_FALSE(matches(binding, k_key_unknown));
    EXPECT_FALSE(matches(ResolvedKey{}, k_key_unknown));
}

TEST(MatchesTest, AMouseMaskDoesNotMakeAKeyMatch) {
    ResolvedKey binding;
    binding.mouse_mask = buttonMask(k_button_left);
    EXPECT_FALSE(matches(binding, k_key_1));
}

// -- matchesButton ----------------------------------------------------------

TEST(MatchesButtonTest, AButtonWhoseBitIsInTheMaskMatches) {
    ResolvedKey binding;
    binding.mouse_mask = buttonMask(k_button_right) | buttonMask(k_button_x2);
    EXPECT_TRUE(matchesButton(binding, k_button_right));
    EXPECT_TRUE(matchesButton(binding, k_button_x2));
}

TEST(MatchesButtonTest, AButtonWhoseBitIsNotInTheMaskDoesNotMatch) {
    ResolvedKey binding;
    binding.mouse_mask = buttonMask(k_button_right);
    EXPECT_FALSE(matchesButton(binding, k_button_left));
    EXPECT_FALSE(matchesButton(ResolvedKey{}, k_button_left));
}

TEST(MatchesButtonTest, NoButtonNeverMatches) {
    ResolvedKey binding;
    binding.mouse_mask = 0xffffffffu;
    EXPECT_FALSE(matchesButton(binding, k_button_none));
}

TEST(MatchesButtonTest, ButtonsAboveThirtyTwoNeverMatchEvenAnAllOnesMask) {
    ResolvedKey binding;
    binding.mouse_mask = 0xffffffffu;
    EXPECT_FALSE(matchesButton(binding, MouseButton{33}));
    EXPECT_FALSE(matchesButton(binding, MouseButton{255}));
}

TEST(MatchesButtonTest, AKeySlotDoesNotMakeAButtonMatch) {
    ResolvedKey binding;
    binding.keys = {k_key_1, k_key_2};
    EXPECT_FALSE(matchesButton(binding, k_button_left));
}

// -- ShellBindings ----------------------------------------------------------

TEST(ShellBindingsTest, DefaultBindingsMatchNothing) {
    ShellBindings const bindings;
    EXPECT_FALSE(matches(bindings.open_menu, k_key_escape));
    EXPECT_FALSE(matchesButton(bindings.map, k_button_left));
    for (ResolvedKey const& slot : bindings.loadout) {
        EXPECT_FALSE(matches(slot, k_key_1));
    }
}

// -- letterOf ---------------------------------------------------------------

TEST(LetterOfTest, LetterKeysGiveTheirUppercaseLetter) {
    EXPECT_EQ(letterOf(k_key_a), std::optional<char>{'A'});
    EXPECT_EQ(letterOf(k_key_s), std::optional<char>{'S'});
    EXPECT_EQ(letterOf(KeyCode{29}), std::optional<char>{'Z'});
}

TEST(LetterOfTest, EveryOtherKeyHasNoLetter) {
    EXPECT_FALSE(letterOf(KeyCode{3}).has_value());
    EXPECT_FALSE(letterOf(KeyCode{30}).has_value());
    EXPECT_FALSE(letterOf(k_key_space).has_value());
    EXPECT_FALSE(letterOf(k_key_unknown).has_value());
}

}  // namespace
}  // namespace unbound::shell
