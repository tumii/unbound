/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/binding_resolve.hpp"

#include <SDL3/SDL.h>
#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/input/bindings.hpp"
#include "src/unbound/input/keymap.hpp"
#include "src/unbound/shell/keys.hpp"
#include "src/unbound/ui/voice_grid.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/state/controls.hpp"

// wheelMaskForName / resolveAction: the app-edge translation from GameConfig's
// SDL-free binding NAMES to InputBindings::Action .
namespace unbound::app {
namespace {

// -- wheelMaskForName ---------------------------------------------------

TEST(WheelMaskForNameTest, TheTwoExactNamesMapToTheirBits) {
    EXPECT_EQ(wheelMaskForName("Mouse Wheel Up"), k_wheel_up_bit);
    EXPECT_EQ(wheelMaskForName("Mouse Wheel Down"), k_wheel_down_bit);
}

TEST(WheelMaskForNameTest, AnythingElseIsZero) {
    EXPECT_EQ(wheelMaskForName("mouse wheel up"), 0);  // case-sensitive
    EXPECT_EQ(wheelMaskForName("Mouse Wheel"), 0);     // not a full match
    EXPECT_EQ(wheelMaskForName(""), 0);
    EXPECT_EQ(wheelMaskForName("Mouse Left"), 0);  // a mouse-button name, not a wheel name
}

// -- resolveAction --------------------------------------------------------

TEST(ResolveActionTest, AWheelUpNameAloneSetsOnlyTheWheelMask) {
    GameConfig::Binding const binding{"Mouse Wheel Up", ""};
    InputBindings::Action out;
    resolveAction(binding, &out);
    EXPECT_EQ(out.wheel_mask, k_wheel_up_bit);
    EXPECT_EQ(out.keys[0], static_cast<std::uint32_t>(SDL_SCANCODE_UNKNOWN));
    EXPECT_EQ(out.keys[1], static_cast<std::uint32_t>(SDL_SCANCODE_UNKNOWN));
    EXPECT_EQ(out.mouse_mask, 0u);
}

TEST(ResolveActionTest, AKeyPlusAWheelDownNameSetsBothTheKeyAndTheWheelMask) {
    GameConfig::Binding const binding{"Q", "Mouse Wheel Down"};
    InputBindings::Action out;
    resolveAction(binding, &out);
    EXPECT_EQ(out.keys[0], static_cast<std::uint32_t>(SDL_SCANCODE_Q));
    EXPECT_EQ(out.wheel_mask, k_wheel_down_bit);
}

TEST(ResolveActionTest, AMouseButtonPlusAWheelUpNameSetsBothTheMouseMaskAndTheWheelMask) {
    GameConfig::Binding const binding{"Mouse Left", "Mouse Wheel Up"};
    InputBindings::Action out;
    resolveAction(binding, &out);
    EXPECT_EQ(out.mouse_mask, static_cast<std::uint32_t>(SDL_BUTTON_LMASK));
    EXPECT_EQ(out.wheel_mask, k_wheel_up_bit);
}

// The two shipped FOV defaults (bind_fov_hold_in = "Mouse
// Middle", bind_fov_hold_out = "Left Alt") resolve to real SDL names.
// resolveAction's own \brief promises only that each name "becomes ... a
// scancode" -- not which of the two key slots it lands in (resolveAction
// packs resolved scancodes into the first free slot rather than mirroring
// primary/secondary position 1:1) -- so this checks that either slot holds
// it rather than pinning an exact keys[] index the header never promises.
TEST(ResolveActionTest, TheShippedFovHoldDefaultsResolveToRealSdlNames) {
    GameConfig::Binding const binding{"Mouse Middle", "Left Alt"};
    InputBindings::Action out;
    resolveAction(binding, &out);
    EXPECT_EQ(out.mouse_mask, static_cast<std::uint32_t>(SDL_BUTTON_MMASK));
    auto const lalt = static_cast<std::uint32_t>(SDL_SCANCODE_LALT);
    EXPECT_TRUE(out.keys[0] == lalt || out.keys[1] == lalt);
}

// -- resolveShellKey / resolveShellBindings ---------------------------------

TEST(ResolveShellKeyTest, PrimaryAndSecondaryNamesLandInSlotOrder) {
    shell::ResolvedKey const key = resolveShellKey(GameConfig::Binding{"Q", "Escape"});
    EXPECT_EQ(key.keys[0], static_cast<shell::KeyCode>(SDL_SCANCODE_Q));
    EXPECT_EQ(key.keys[1], static_cast<shell::KeyCode>(SDL_SCANCODE_ESCAPE));
    EXPECT_EQ(key.mouse_mask, 0u);
}

TEST(ResolveShellKeyTest, AMouseNameSetsTheMaskAndLeavesItsKeySlotUnbound) {
    shell::ResolvedKey const key = resolveShellKey(GameConfig::Binding{"Mouse Right", "Q"});
    EXPECT_EQ(key.keys[0], shell::k_key_unknown);
    EXPECT_EQ(key.keys[1], static_cast<shell::KeyCode>(SDL_SCANCODE_Q));
    EXPECT_EQ(key.mouse_mask, static_cast<std::uint32_t>(mouseMaskForName("Mouse Right")));
    EXPECT_TRUE(shell::matchesButton(key, shell::k_button_right));
}

TEST(ResolveShellKeyTest, EmptyNamesGiveAnUnboundKey) {
    shell::ResolvedKey const key = resolveShellKey(GameConfig::Binding{"", ""});
    EXPECT_EQ(key.keys[0], shell::k_key_unknown);
    EXPECT_EQ(key.keys[1], shell::k_key_unknown);
    EXPECT_EQ(key.mouse_mask, 0u);
}

TEST(ResolveShellBindingsTest, EachMemberComesFromTheSameNamedConfigField) {
    GameConfig config;
    config.bind_open_menu = GameConfig::Binding{"F10", ""};
    config.bind_screenshot = GameConfig::Binding{"", "Home"};
    shell::ShellBindings const bindings = resolveShellBindings(config);
    EXPECT_TRUE(shell::matches(bindings.open_menu, shell::k_key_f10));
    EXPECT_TRUE(shell::matches(bindings.screenshot, shell::k_key_home));
    EXPECT_FALSE(shell::matches(bindings.open_menu, shell::k_key_home));
}

TEST(ResolveShellBindingsTest, LoadoutIndexIIsBindLoadoutIPlusOne) {
    GameConfig config;
    config.bind_loadout_1 = GameConfig::Binding{"1", ""};
    config.bind_loadout_9 = GameConfig::Binding{"9", ""};
    shell::ShellBindings const bindings = resolveShellBindings(config);
    EXPECT_TRUE(shell::matches(bindings.loadout[0], shell::k_key_1));
    EXPECT_TRUE(shell::matches(bindings.loadout[8], shell::k_key_9));
    EXPECT_FALSE(shell::matches(bindings.loadout[0], shell::k_key_9));
}

// Each spectator speed, HUD and fly-boost member comes from its own bind_spec_* field: a key
// written into one field is matched by that member and by none of the other five.
TEST(ResolveShellBindingsTest, EachSpectatorSpeedHudAndBoostMemberComesFromItsField) {
    using Field = GameConfig::Binding GameConfig::*;
    using Member = shell::ResolvedKey shell::ShellBindings::*;
    std::array<std::pair<Field, Member>, 6> const pairs{{
        {&GameConfig::bind_spec_slower, &shell::ShellBindings::spec_slower},
        {&GameConfig::bind_spec_faster, &shell::ShellBindings::spec_faster},
        {&GameConfig::bind_spec_pause, &shell::ShellBindings::spec_pause},
        {&GameConfig::bind_spec_speed_reset, &shell::ShellBindings::spec_speed_reset},
        {&GameConfig::bind_spec_hud, &shell::ShellBindings::spec_hud},
        {&GameConfig::bind_spec_fly_boost, &shell::ShellBindings::spec_fly_boost},
    }};
    auto const f12 = static_cast<shell::KeyCode>(SDL_SCANCODE_F12);
    auto const home = static_cast<shell::KeyCode>(SDL_SCANCODE_HOME);
    for (std::size_t i = 0; i < pairs.size(); ++i) {
        GameConfig config;
        for (auto const& [field, member] : pairs) config.*field = GameConfig::Binding{"", ""};
        config.*pairs[i].first = GameConfig::Binding{"F12", "Home"};
        shell::ShellBindings const bindings = resolveShellBindings(config);
        for (std::size_t j = 0; j < pairs.size(); ++j) {
            EXPECT_EQ(shell::matches(bindings.*pairs[j].second, f12), i == j) << i << " " << j;
            EXPECT_EQ(shell::matches(bindings.*pairs[j].second, home), i == j) << i << " " << j;
        }
    }
}

// -- voice grid -------------------------------------------------------------

// The 15 voice-grid fields in the grid-index order the keys.hpp doc names.
std::array<GameConfig::Binding GameConfig::*, ui::k_voice_grid_size> voiceGridFields() {
    return {&GameConfig::bind_voice_top_1, &GameConfig::bind_voice_top_2,
            &GameConfig::bind_voice_top_3, &GameConfig::bind_voice_top_4,
            &GameConfig::bind_voice_top_5, &GameConfig::bind_voice_mid_1,
            &GameConfig::bind_voice_mid_2, &GameConfig::bind_voice_mid_3,
            &GameConfig::bind_voice_mid_4, &GameConfig::bind_voice_mid_5,
            &GameConfig::bind_voice_bot_1, &GameConfig::bind_voice_bot_2,
            &GameConfig::bind_voice_bot_3, &GameConfig::bind_voice_bot_4,
            &GameConfig::bind_voice_bot_5};
}

TEST(VoiceGridConfigTest, DefaultsAreTheCanonicalLettersByPosition) {
    GameConfig const d{};
    auto const fields = voiceGridFields();
    for (std::size_t i = 0; i < ui::k_voice_grid_size; ++i) {
        EXPECT_EQ((d.*fields[i]).primary, std::string(1, ui::k_voice_grid_letters[i])) << i;
        EXPECT_EQ((d.*fields[i]).secondary, "") << i;
    }
}

TEST(ResolveShellBindingsTest, BindVoiceMid3IsVoiceGridSeven) {
    GameConfig config;
    config.bind_voice_mid_3 = GameConfig::Binding{"K", ""};
    shell::ShellBindings const bindings = resolveShellBindings(config);
    EXPECT_TRUE(
        shell::matches(bindings.voice_grid[7], static_cast<shell::KeyCode>(SDL_SCANCODE_K)));
}

TEST(ResolveShellBindingsTest, EachVoiceGridFieldLandsAtItsGridIndex) {
    auto const fields = voiceGridFields();
    for (std::size_t i = 0; i < ui::k_voice_grid_size; ++i) {
        GameConfig config;
        config.*fields[i] = GameConfig::Binding{"F12", ""};
        shell::ShellBindings const bindings = resolveShellBindings(config);
        auto const f12 = static_cast<shell::KeyCode>(SDL_SCANCODE_F12);
        for (std::size_t j = 0; j < ui::k_voice_grid_size; ++j) {
            EXPECT_EQ(shell::matches(bindings.voice_grid[j], f12), i == j) << i << " " << j;
        }
    }
}

// The default config resolved and read through voiceMenuKeyOf, as the menu will.
TEST(ResolveShellBindingsTest, DefaultVoiceGridGivesEachPositionsLetter) {
    shell::ShellBindings const bindings = resolveShellBindings(GameConfig{});
    for (char const letter : ui::k_voice_grid_letters) {
        auto const key = static_cast<shell::KeyCode>(SDL_SCANCODE_A + (letter - 'A'));
        EXPECT_EQ(shell::voiceMenuKeyOf(key, bindings.voice_grid), std::optional<char>{letter});
    }
    EXPECT_EQ(shell::voiceMenuKeyOf(shell::k_key_1, bindings.voice_grid), std::optional<char>{'1'});
    EXPECT_EQ(shell::voiceMenuKeyOf(shell::k_key_0, bindings.voice_grid), std::optional<char>{'0'});
    EXPECT_EQ(shell::voiceMenuKeyOf(shell::k_key_y, bindings.voice_grid), std::optional<char>{'Y'});
    EXPECT_EQ(shell::voiceMenuKeyOf(shell::k_key_n, bindings.voice_grid), std::optional<char>{'N'});
    EXPECT_FALSE(
        shell::voiceMenuKeyOf(static_cast<shell::KeyCode>(SDL_SCANCODE_H), bindings.voice_grid)
            .has_value());
    EXPECT_FALSE(shell::voiceMenuKeyOf(shell::k_key_escape, bindings.voice_grid).has_value());
}

// -- Smoke: config override -> resolved binding -> wheel notch -> mapper ----
// The same path main.cpp takes: a personal config that still binds
// bind_weapon_next to the wheel (next/prev default unbound so
// the wheel steps FOV in first person instead, but a config MAY re-bind them)
// resolves to a wheel-bound Action, a down notch turns
// into a one-frame action level, and KeyMapper advances select_slot to the
// next occupied slot exactly as a real wheel-down would in play.
TEST(WheelBindingSmokeTest, WeaponNextBoundToTheWheelOnADownNotchAdvancesToTheNextOccupiedSlot) {
    GameConfig config;
    config.bind_weapon_next = GameConfig::Binding{"Mouse Wheel Down", ""};
    config.bind_weapon_prev = GameConfig::Binding{"Mouse Wheel Up", ""};
    InputBindings bindings;
    resolveAction(config.bind_weapon_next,
                  &bindings.actions[static_cast<std::size_t>(InputAction::k_weapon_next)]);
    resolveAction(config.bind_weapon_prev,
                  &bindings.actions[static_cast<std::size_t>(InputAction::k_weapon_prev)]);

    WheelNotches notches;
    notches.down = true;
    ActionLevels levels{};
    applyWheelNotches(bindings, notches, &levels);
    ASSERT_TRUE(levels[static_cast<std::size_t>(InputAction::k_weapon_next)]);

    KeyMapper mapper;
    EgoContext ego;
    ego.has_body = true;
    ego.grounded = true;
    ego.weapons = defaultLoadout(suit::SuitType::k_heavy).weapons;  // every slot occupied, no gaps
    ego.current_slot = 1;                                           // sidearm

    PlayerInputState const out =
        mapper.map(levels, ego, KeymapSettings{}, tickFromNanos(0), Vec3d{}, MouseLookAngles{});
    EXPECT_EQ(out.intents.select_slot, 2);  // the next occupied slot after sidearm (1) is small (2)
}

}  // namespace
}  // namespace unbound::app
