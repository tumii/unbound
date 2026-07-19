#include "src/fpsz/config/game_config.hpp"

#include <string>
#include <vector>

#include "gtest/gtest.h"

// Config-as-data: a typo in the file must never take the game down (bad
// values warn and keep defaults), and the serialized form must parse back to
// the same config (the browser UI round-trips through exactly this text).
namespace fpsz {
namespace {

TEST(GameConfigTest, EmptyTextYieldsDefaults) {
    std::vector<std::string> warnings;
    GameConfig const config = parseGameConfig("", &warnings);
    EXPECT_EQ(config.window_width, 1280);
    EXPECT_EQ(config.window_height, 720);
    EXPECT_EQ(config.player_name, "player");
    EXPECT_EQ(config.bind_jump.primary, "Up");
    EXPECT_EQ(config.bind_jump.secondary, "Left Ctrl");
    EXPECT_TRUE(warnings.empty());
}

TEST(GameConfigTest, SerializedDefaultsParseBackIdentically) {
    GameConfig const defaults;
    std::vector<std::string> warnings;
    GameConfig const round = parseGameConfig(serializeGameConfig(defaults), &warnings);
    EXPECT_TRUE(warnings.empty()) << (warnings.empty() ? std::string{} : warnings.front());
    EXPECT_EQ(round.window_width, defaults.window_width);
    EXPECT_EQ(round.window_height, defaults.window_height);
    EXPECT_EQ(round.max_render_fps, defaults.max_render_fps);
    EXPECT_EQ(round.render_mode, defaults.render_mode);
    EXPECT_EQ(round.player_name, defaults.player_name);
    EXPECT_EQ(round.player_color_r, defaults.player_color_r);
    EXPECT_EQ(round.player_color_g, defaults.player_color_g);
    EXPECT_EQ(round.player_color_b, defaults.player_color_b);
    EXPECT_EQ(round.effect_color_r, defaults.effect_color_r);
    EXPECT_EQ(round.effect_color_g, defaults.effect_color_g);
    EXPECT_EQ(round.effect_color_b, defaults.effect_color_b);
    EXPECT_EQ(round.map_path, defaults.map_path);
    EXPECT_EQ(round.net_port, defaults.net_port);
    EXPECT_EQ(round.server_clamp, defaults.server_clamp);
    EXPECT_EQ(round.bind_move_left.primary, defaults.bind_move_left.primary);
    EXPECT_EQ(round.bind_move_left.secondary, defaults.bind_move_left.secondary);
    EXPECT_EQ(round.bind_move_forward.primary, defaults.bind_move_forward.primary);
    EXPECT_EQ(round.bind_move_forward.secondary, defaults.bind_move_forward.secondary);
    EXPECT_EQ(round.bind_move_back.primary, defaults.bind_move_back.primary);
    EXPECT_EQ(round.bind_move_back.secondary, defaults.bind_move_back.secondary);
    EXPECT_EQ(round.bind_jet.primary, defaults.bind_jet.primary);
    EXPECT_EQ(round.bind_jet.secondary, defaults.bind_jet.secondary);
    EXPECT_EQ(round.view_mode, defaults.view_mode);
    EXPECT_EQ(round.bind_toggle_view.primary, defaults.bind_toggle_view.primary);
    EXPECT_EQ(round.bind_toggle_view.secondary, defaults.bind_toggle_view.secondary);
    EXPECT_EQ(round.bind_toggle_slice_view.primary, defaults.bind_toggle_slice_view.primary);
    EXPECT_EQ(round.bind_toggle_slice_view.secondary, defaults.bind_toggle_slice_view.secondary);
    EXPECT_EQ(round.bind_weapon_5.secondary, defaults.bind_weapon_5.secondary);
}

TEST(GameConfigTest, OverridesParse) {
    std::string const text =
        "# my setup\n"
        "window_width = 1920\n"
        "window_height = 1080\n"
        "player_name = Shazbot Enjoyer\n"
        "player_color = #FF8000\n"
        "effect_color = #00E0FF\n"
        "bind_jump = Right Ctrl, Keypad 0\n"
        "bind_jet = \n"  // unbind entirely (mouse still jets)
        "bind_move_forward = Up\n"
        "bind_move_back = Down\n"
        "net_port = 12345\n";
    std::vector<std::string> warnings;
    GameConfig const config = parseGameConfig(text, &warnings);
    EXPECT_TRUE(warnings.empty());
    EXPECT_EQ(config.window_width, 1920);
    EXPECT_EQ(config.window_height, 1080);
    EXPECT_EQ(config.player_name, "Shazbot Enjoyer");  // spaces survive
    EXPECT_EQ(config.player_color_r, 255);
    EXPECT_EQ(config.player_color_g, 128);
    EXPECT_EQ(config.player_color_b, 0);
    EXPECT_EQ(config.effect_color_r, 0);
    EXPECT_EQ(config.effect_color_g, 224);
    EXPECT_EQ(config.effect_color_b, 255);
    EXPECT_EQ(config.bind_jump.primary, "Right Ctrl");
    EXPECT_EQ(config.bind_jump.secondary, "Keypad 0");
    EXPECT_TRUE(config.bind_jet.primary.empty());
    EXPECT_EQ(config.bind_move_forward.primary, "Up");
    EXPECT_EQ(config.bind_move_back.primary, "Down");
    EXPECT_EQ(config.net_port, 12345);
    // Untouched keys keep their defaults.
    EXPECT_EQ(config.bind_ski.primary, "Down");
}

TEST(GameConfigTest, ServerClampParsesDefaultsAndRoundTrips) {
    std::vector<std::string> warnings;
    // Default is unclamped ("none").
    EXPECT_EQ(parseGameConfig("", &warnings).server_clamp, "none");
    // Both accepted values parse cleanly.
    EXPECT_EQ(parseGameConfig("server_clamp = y0\n", &warnings).server_clamp, "y0");
    EXPECT_EQ(parseGameConfig("server_clamp = none\n", &warnings).server_clamp, "none");
    EXPECT_TRUE(warnings.empty());
    // Anything else warns and keeps the default.
    GameConfig const bad = parseGameConfig("server_clamp = sometimes\n", &warnings);
    EXPECT_EQ(bad.server_clamp, "none");
    EXPECT_EQ(warnings.size(), 1u);
    // Survives a serialize -> parse round-trip.
    GameConfig y0;
    y0.server_clamp = "y0";
    std::vector<std::string> round_warnings;
    EXPECT_EQ(parseGameConfig(serializeGameConfig(y0), &round_warnings).server_clamp, "y0");
    EXPECT_TRUE(round_warnings.empty());
}

TEST(GameConfigTest, RenderModeParsesAndDefaults) {
    std::vector<std::string> warnings;
    // Default is the 2D slice view.
    EXPECT_EQ(parseGameConfig("", &warnings).render_mode, "2d");
    // Both accepted values parse cleanly.
    EXPECT_EQ(parseGameConfig("render_mode = 3d\n", &warnings).render_mode, "3d");
    EXPECT_EQ(parseGameConfig("render_mode = 2d\n", &warnings).render_mode, "2d");
    EXPECT_TRUE(warnings.empty());
    // Anything else warns and keeps the default.
    GameConfig const config = parseGameConfig("render_mode = wireframe\n", &warnings);
    EXPECT_EQ(config.render_mode, "2d");
    EXPECT_EQ(warnings.size(), 1u);
}

TEST(GameConfigTest, ViewModeParsesAndDefaults) {
    std::vector<std::string> warnings;
    // Default is the classic side view.
    EXPECT_EQ(parseGameConfig("", &warnings).view_mode, "side");
    // All three presentation modes parse cleanly.
    EXPECT_EQ(parseGameConfig("view_mode = third\n", &warnings).view_mode, "third");
    EXPECT_EQ(parseGameConfig("view_mode = side\n", &warnings).view_mode, "side");
    EXPECT_EQ(parseGameConfig("view_mode = first\n", &warnings).view_mode, "first");
    EXPECT_TRUE(warnings.empty());
    // Anything else warns and keeps the default.
    GameConfig const config = parseGameConfig("view_mode = orbit\n", &warnings);
    EXPECT_EQ(config.view_mode, "side");
    EXPECT_EQ(warnings.size(), 1u);
}

TEST(GameConfigTest, ToggleViewBindingParsesAndDefaults) {
    std::vector<std::string> warnings;
    EXPECT_EQ(parseGameConfig("", &warnings).bind_toggle_view.primary, "Z");
    EXPECT_TRUE(parseGameConfig("", &warnings).bind_toggle_view.secondary.empty());
    // Key-down-edge driven like the weapon slots, so keyboard names only.
    GameConfig const config = parseGameConfig("bind_toggle_view = X, Keypad 5\n", &warnings);
    EXPECT_EQ(config.bind_toggle_view.primary, "X");
    EXPECT_EQ(config.bind_toggle_view.secondary, "Keypad 5");
    EXPECT_TRUE(warnings.empty());
}

TEST(GameConfigTest, ToggleSliceViewBindingParsesAndDefaults) {
    std::vector<std::string> warnings;
    // Provisional default V (the user picks the final side-switch bind).
    EXPECT_EQ(parseGameConfig("", &warnings).bind_toggle_slice_view.primary, "X");
    EXPECT_TRUE(parseGameConfig("", &warnings).bind_toggle_slice_view.secondary.empty());
    GameConfig const config = parseGameConfig("bind_toggle_slice_view = B, Keypad 6\n", &warnings);
    EXPECT_EQ(config.bind_toggle_slice_view.primary, "B");
    EXPECT_EQ(config.bind_toggle_slice_view.secondary, "Keypad 6");
    EXPECT_TRUE(warnings.empty());
}

TEST(GameConfigTest, BadValuesWarnAndKeepDefaults) {
    std::string const text =
        "window_width = enormous\n"
        "player_color = ff8000\n"  // missing '#'
        "net_port = 99999\n"       // out of range
        "max_render_fps = -5\n"    // out of range
        "mystery_knob = 42\n"      // unknown key
        "just some words\n";       // no '='
    std::vector<std::string> warnings;
    GameConfig const config = parseGameConfig(text, &warnings);
    EXPECT_EQ(config.window_width, 1280);
    EXPECT_EQ(config.player_color_r, 76);
    EXPECT_EQ(config.net_port, 7777);
    EXPECT_EQ(config.max_render_fps, 240.0);
    EXPECT_EQ(warnings.size(), 6u);
}

TEST(GameConfigTest, MissingFileYieldsDefaultsWithANote) {
    std::vector<std::string> warnings;
    GameConfig const config = loadGameConfig("does/not/exist.cfg", &warnings);
    EXPECT_EQ(config.window_width, 1280);
    ASSERT_EQ(warnings.size(), 1u);
}

}  // namespace
}  // namespace fpsz
