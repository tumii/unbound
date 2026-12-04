/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/keys.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <optional>

#include "src/unbound/ui/voice_grid.hpp"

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

// -- voiceMenuKeyOf ---------------------------------------------------------

using Grid = std::array<ResolvedKey, ui::k_voice_grid_size>;

// The letter key of `letter` ('A'..'Z'), the inverse of letterOf.
KeyCode letterKey(char letter) { return k_key_a + static_cast<KeyCode>(letter - 'A'); }

// Each grid position bound to the key of its canonical letter, as the default layout does.
Grid letterGrid() {
    Grid grid{};
    for (std::size_t i = 0; i < ui::k_voice_grid_size; ++i) {
        grid[i].keys[0] = letterKey(ui::k_voice_grid_letters[i]);
    }
    return grid;
}

TEST(VoiceMenuKeyOfTest, EachGridKeyGivesItsPositionsLetter) {
    Grid const grid = letterGrid();
    for (std::size_t i = 0; i < ui::k_voice_grid_size; ++i) {
        char const letter = ui::k_voice_grid_letters[i];
        ASSERT_EQ(letterOf(letterKey(letter)), std::optional<char>{letter});
        EXPECT_EQ(voiceMenuKeyOf(letterKey(letter), grid), std::optional<char>{letter}) << i;
    }
}

TEST(VoiceMenuKeyOfTest, DigitKeysGiveTheirDigits) {
    Grid const grid = letterGrid();
    std::array<KeyCode, 9> const digits = {k_key_1, k_key_2, k_key_3, k_key_4, k_key_5,
                                           k_key_6, k_key_7, k_key_8, k_key_9};
    for (std::size_t i = 0; i < digits.size(); ++i) {
        EXPECT_EQ(voiceMenuKeyOf(digits[i], grid), std::optional<char>{static_cast<char>('1' + i)});
    }
    EXPECT_EQ(voiceMenuKeyOf(k_key_0, grid), std::optional<char>{'0'});
}

TEST(VoiceMenuKeyOfTest, VoteKeysGiveYAndN) {
    Grid const grid = letterGrid();
    EXPECT_EQ(voiceMenuKeyOf(k_key_y, grid), std::optional<char>{'Y'});
    EXPECT_EQ(voiceMenuKeyOf(k_key_n, grid), std::optional<char>{'N'});
}

TEST(VoiceMenuKeyOfTest, DigitsAndVoteKeysNeedNoGridBinding) {
    EXPECT_EQ(voiceMenuKeyOf(k_key_5, Grid{}), std::optional<char>{'5'});
    EXPECT_EQ(voiceMenuKeyOf(k_key_y, Grid{}), std::optional<char>{'Y'});
}

TEST(VoiceMenuKeyOfTest, OtherKeysGiveNothing) {
    Grid const grid = letterGrid();
    EXPECT_FALSE(voiceMenuKeyOf(k_key_unknown, grid).has_value());
    EXPECT_FALSE(voiceMenuKeyOf(k_key_escape, grid).has_value());
    EXPECT_FALSE(voiceMenuKeyOf(letterKey('H'), grid).has_value());
    EXPECT_FALSE(voiceMenuKeyOf(k_key_q, Grid{}).has_value());
}

TEST(VoiceMenuKeyOfTest, BothSlotsOfARebindGiveThePositionsLetter) {
    Grid grid = letterGrid();
    grid[0].keys = {letterKey('H'), k_key_q};
    char const first = ui::k_voice_grid_letters[0];
    EXPECT_EQ(voiceMenuKeyOf(letterKey('H'), grid), std::optional<char>{first});
    EXPECT_EQ(voiceMenuKeyOf(k_key_q, grid), std::optional<char>{first});
}

TEST(VoiceMenuKeyOfTest, AGridBindingWinsOverTheFixedDigit) {
    Grid grid = letterGrid();
    grid[1].keys[0] = k_key_1;
    EXPECT_EQ(voiceMenuKeyOf(k_key_1, grid), std::optional<char>{ui::k_voice_grid_letters[1]});
    EXPECT_EQ(voiceMenuKeyOf(k_key_2, grid), std::optional<char>{'2'});
}

TEST(VoiceMenuKeyOfTest, AGridBindingWinsOverTheFixedVoteKeys) {
    Grid grid = letterGrid();
    grid[4].keys[1] = k_key_y;
    grid[9].keys[0] = k_key_n;
    EXPECT_EQ(voiceMenuKeyOf(k_key_y, grid), std::optional<char>{ui::k_voice_grid_letters[4]});
    EXPECT_EQ(voiceMenuKeyOf(k_key_n, grid), std::optional<char>{ui::k_voice_grid_letters[9]});
}

TEST(VoiceMenuKeyOfTest, AKeyOnSeveralPositionsGivesTheLowestIndex) {
    Grid grid{};
    grid[3].keys[0] = k_key_f5;
    grid[0].keys[1] = k_key_f5;
    EXPECT_EQ(voiceMenuKeyOf(k_key_f5, grid), std::optional<char>{ui::k_voice_grid_letters[0]});
}

TEST(VoiceMenuKeyOfTest, AMouseOnlyGridBindingMatchesNoKey) {
    Grid grid{};
    grid[0].mouse_mask = 0xffffffffu;
    EXPECT_FALSE(voiceMenuKeyOf(k_key_q, grid).has_value());
    EXPECT_FALSE(voiceMenuKeyOf(k_key_f5, grid).has_value());
    EXPECT_FALSE(voiceMenuKeyOf(k_key_unknown, grid).has_value());
}

TEST(ShellBindingsTest, DefaultVoiceGridMatchesNoLetter) {
    ShellBindings const bindings;
    for (char const letter : ui::k_voice_grid_letters) {
        EXPECT_FALSE(voiceMenuKeyOf(letterKey(letter), bindings.voice_grid).has_value());
    }
}

}  // namespace
}  // namespace unbound::shell
