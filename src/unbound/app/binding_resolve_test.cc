#include "src/unbound/app/binding_resolve.hpp"

#include <SDL3/SDL.h>
#include <gtest/gtest.h>

#include <cstdint>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/input/bindings.hpp"
#include "src/unbound/input/keymap.hpp"
#include "src/unbound/shell/keys.hpp"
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
// primary/secondary position 1:1, and matchesBinding's own \brief says
// exactly that: it "matches EITHER slot" -- so this checks presence via
// matchesBinding, the same query the real key-down handler makes, rather
// than pinning an exact keys[] index the header never promises).
TEST(ResolveActionTest, TheShippedFovHoldDefaultsResolveToRealSdlNames) {
    GameConfig::Binding const binding{"Mouse Middle", "Left Alt"};
    InputBindings::Action out;
    resolveAction(binding, &out);
    EXPECT_EQ(out.mouse_mask, static_cast<std::uint32_t>(SDL_BUTTON_MMASK));
    EXPECT_TRUE(matchesBinding(static_cast<std::uint32_t>(SDL_SCANCODE_LALT), out.keys));
}

// -- matchesBinding ---------------------------------------------------------

TEST(MatchesBindingTest, UnknownNeverMatchesEvenAnUnboundSlot) {
    std::uint32_t const slots[2]{static_cast<std::uint32_t>(SDL_SCANCODE_Q), 0};
    EXPECT_FALSE(matchesBinding(0, slots));
    EXPECT_TRUE(matchesBinding(static_cast<std::uint32_t>(SDL_SCANCODE_Q), slots));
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
