/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/config/game_config.hpp"

#include <algorithm>
#include <array>
#include <climits>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/config/connection_limit.hpp"
#include "src/unbound/config/game_config_fields.hpp"
#include "src/unbound/render/hud_layout.hpp"
#include "unbound/common/file_kinds.hpp"
#include "unbound/common/gender.hpp"
#include "unbound/game/bot_limit.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/offered_modes.hpp"
#include "unbound/game/player_limit.hpp"
#include "unbound/game/round_roster.hpp"

// Config-as-data: a typo in the file must never take the game down (bad
// values warn and keep defaults), and the serialized form must parse back to
// the same config (the browser UI round-trips through exactly this text).
namespace unbound {
namespace {

// The loadouts domain's suit/weapon-slot EnumFields start with EMPTY choices (config stays free of
// a `physics` dependency -- see game_config_fields.hpp's setEnumFieldChoices, filled for real by
// config/loadout_config.hpp's installLoadoutChoices at startup). This module's own round-trip tests
// below need SOME choices installed so this file's own default values parse back rather than
// warning, so a global constructor installs a minimal set (covering exactly GameConfig's own
// loadout defaults) once, before any TEST body runs.
bool const k_g_loadout_test_choices_installed = [] {
    std::vector<std::string_view> const suit_choices = {"light", "medium", "heavy"};
    std::vector<std::string_view> const weapon_choices = {
        "none", "pistol", "shotgun", "chaingun_s", "disc_launcher_s", "disc_launcher_m", "mortar"};
    std::vector<std::string_view> const melee_choices = {"sword", "shock_baton", "speed_lance",
                                                         "buckler"};
    for (int i = 1; i <= 9; ++i) {
        std::string const n = std::to_string(i);
        setEnumFieldChoices("loadout_" + n + "_suit", suit_choices);
        setEnumFieldChoices("loadout_" + n + "_melee", melee_choices);
        setEnumFieldChoices("loadout_" + n + "_weapon_1", weapon_choices);
        setEnumFieldChoices("loadout_" + n + "_weapon_2", weapon_choices);
        setEnumFieldChoices("loadout_" + n + "_weapon_3", weapon_choices);
        setEnumFieldChoices("loadout_" + n + "_weapon_4", weapon_choices);
        setEnumFieldChoices("loadout_" + n + "_arm_weapon", weapon_choices);
    }
    return true;
}();

TEST(GameConfigTest, EmptyTextYieldsDefaults) {
    std::vector<std::string> warnings;
    GameConfig const config = parseGameConfig("", &warnings);
    EXPECT_EQ(config.window_width, 1280);
    EXPECT_EQ(config.window_height, 720);
    EXPECT_EQ(config.player_name, "player");
    EXPECT_TRUE(config.bind_jump.primary.empty());
    EXPECT_EQ(config.bind_up_jump.primary, GameConfig{}.bind_up_jump.primary);
    EXPECT_EQ(config.bind_up_jump.secondary, GameConfig{}.bind_up_jump.secondary);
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
    EXPECT_EQ(round.bind_weapon_slot_4.secondary, defaults.bind_weapon_slot_4.secondary);
    EXPECT_EQ(round.bind_weapon_next.primary, defaults.bind_weapon_next.primary);
    EXPECT_EQ(round.bind_weapon_prev.primary, defaults.bind_weapon_prev.primary);
}

TEST(GameConfigTest, AttachModeHoldAndToggleRoundTrip) {
    for (std::string const mode : {"hold", "toggle"}) {
        std::vector<std::string> warnings;
        GameConfig const parsed = parseGameConfig("attach_mode = " + mode + "\n", &warnings);
        EXPECT_TRUE(warnings.empty()) << mode;
        EXPECT_EQ(parsed.attach_mode, mode);
        GameConfig const round = parseGameConfig(serializeGameConfig(parsed), &warnings);
        EXPECT_TRUE(warnings.empty()) << mode;
        EXPECT_EQ(round.attach_mode, mode);
    }
}

TEST(GameConfigTest, AttachModeSideWarnsAndKeepsTheDefault) {
    std::vector<std::string> warnings;
    GameConfig const config = parseGameConfig("attach_mode = side\n", &warnings);
    EXPECT_FALSE(warnings.empty());
    EXPECT_EQ(config.attach_mode, GameConfig{}.attach_mode);
    EXPECT_EQ(config.attach_mode, "hold");
}

// IntField / DoubleField: an out-of-range value's one note names the field's allowed range.
TEST(GameConfigTest, OutOfRangeNumberNoteNamesTheAllowedRange) {
    std::optional<IntField> int_field;
    std::string int_key;
    std::optional<DoubleField> double_field;
    std::string double_key;
    for (FieldDescriptor const& descriptor : fieldDescriptors()) {
        if (auto const* field = std::get_if<IntField>(&descriptor.spec); field && !int_field) {
            int_field = *field;
            int_key = std::string(descriptor.key);
        }
        if (auto const* field = std::get_if<DoubleField>(&descriptor.spec);
            field && !double_field) {
            double_field = *field;
            double_key = std::string(descriptor.key);
        }
    }
    ASSERT_TRUE(int_field.has_value());
    ASSERT_TRUE(double_field.has_value());

    std::vector<std::string> warnings;
    static_cast<void>(parseGameConfig(
        int_key + " = " + std::to_string(static_cast<long long>(int_field->max) + 1) + "\n",
        &warnings));
    ASSERT_EQ(warnings.size(), 1U);
    std::string const int_range =
        "allowed [" + std::to_string(int_field->min) + ", " + std::to_string(int_field->max) + "]";
    EXPECT_NE(warnings.front().find(int_key), std::string::npos) << warnings.front();
    EXPECT_NE(warnings.front().find(int_range), std::string::npos) << warnings.front();

    warnings.clear();
    static_cast<void>(parseGameConfig(double_key + " = nan\n", &warnings));
    ASSERT_EQ(warnings.size(), 1U);
    std::ostringstream double_range;
    double_range << "allowed [" << double_field->min << ", " << double_field->max << "]";
    EXPECT_NE(warnings.front().find(double_key), std::string::npos) << warnings.front();
    EXPECT_NE(warnings.front().find(double_range.str()), std::string::npos) << warnings.front();
}

// StringField: an empty value parses to the empty string without a note.
TEST(GameConfigTest, EmptyStringFieldValueParsesWithoutANote) {
    for (FieldDescriptor const& descriptor : fieldDescriptors()) {
        auto const* field = std::get_if<StringField>(&descriptor.spec);
        if (field == nullptr) continue;
        std::vector<std::string> warnings;
        GameConfig const config = parseGameConfig(std::string(descriptor.key) + " =\n", &warnings);
        EXPECT_TRUE(warnings.empty()) << descriptor.key;
        EXPECT_EQ(config.*field->member, "") << descriptor.key;
    }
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
    EXPECT_EQ(config.bind_ski.primary, GameConfig{}.bind_ski.primary);
}

TEST(GameConfigTest, AutoCloseSpawnScreenDefaultsOnAndRoundTripsOff) {
    EXPECT_TRUE(GameConfig{}.auto_close_spawn_screen);
    std::vector<std::string> warnings;
    EXPECT_TRUE(parseGameConfig("", &warnings).auto_close_spawn_screen);
    GameConfig const off = parseGameConfig("auto_close_spawn_screen = false\n", &warnings);
    EXPECT_TRUE(warnings.empty()) << (warnings.empty() ? std::string{} : warnings.front());
    EXPECT_FALSE(off.auto_close_spawn_screen);
    EXPECT_FALSE(parseGameConfig(serializeGameConfig(off), &warnings).auto_close_spawn_screen);
}

TEST(GameConfigTest, AutoCloseSpawnScreenIsAnAdvancedGameDomainBool) {
    auto const& descriptors = fieldDescriptors();
    auto const it =
        std::find_if(descriptors.begin(), descriptors.end(),
                     [](FieldDescriptor const& f) { return f.key == "auto_close_spawn_screen"; });
    ASSERT_NE(it, descriptors.end());
    EXPECT_EQ(it->section, ConfigSection::k_game);
    EXPECT_TRUE(it->advanced);
    EXPECT_FALSE(it->hidden);
    BoolField const* field = std::get_if<BoolField>(&it->spec);
    ASSERT_NE(field, nullptr);
    EXPECT_EQ(field->member, &GameConfig::auto_close_spawn_screen);
}

TEST(GameConfigTest, BindUpJetDefaultsUnboundAndRoundTripsThroughTheInputDomain) {
    EXPECT_TRUE(GameConfig{}.bind_up_jet.primary.empty());
    EXPECT_TRUE(GameConfig{}.bind_up_jet.secondary.empty());
    GameConfig bound;
    bound.bind_up_jet = {"Mouse Right", "Keypad 7"};
    DomainParseResult const input = parseGameConfigDomain(
        ConfigSection::k_input, serializeGameConfigDomain(ConfigSection::k_input, bound));
    EXPECT_TRUE(input.ok());
    EXPECT_TRUE(input.warnings.empty());
    EXPECT_EQ(input.config.bind_up_jet.primary, "Mouse Right");
    EXPECT_EQ(input.config.bind_up_jet.secondary, "Keypad 7");
}

TEST(GameConfigTest, AutoCloseSpawnScreenRoundTripsThroughTheGameDomain) {
    GameConfig off;
    off.auto_close_spawn_screen = false;
    DomainParseResult const game = parseGameConfigDomain(
        ConfigSection::k_game, serializeGameConfigDomain(ConfigSection::k_game, off));
    EXPECT_TRUE(game.ok());
    EXPECT_TRUE(game.warnings.empty());
    EXPECT_FALSE(game.config.auto_close_spawn_screen);
}

// The kill-cam is on by default and can be turned off; SPAWN NOW's binding parses
// and survives a serialize round trip.
TEST(GameConfigTest, KillCamDefaultsOnAndParsesOff) {
    EXPECT_TRUE(GameConfig{}.kill_cam);
    std::vector<std::string> warnings;
    GameConfig const off = parseGameConfig("kill_cam = false\n", &warnings);
    EXPECT_TRUE(warnings.empty()) << (warnings.empty() ? std::string{} : warnings.front());
    EXPECT_FALSE(off.kill_cam);
    EXPECT_FALSE(parseGameConfig(serializeGameConfig(off), &warnings).kill_cam);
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

TEST(GameConfigTest, ServerClampAcceptsNoSliceAndRoundTrips) {
    std::vector<std::string> warnings;
    EXPECT_EQ(parseGameConfig("server_clamp = no_slice\n", &warnings).server_clamp, "no_slice");
    EXPECT_TRUE(warnings.empty());

    GameConfig no_slice;
    no_slice.server_clamp = "no_slice";
    std::vector<std::string> round_warnings;
    EXPECT_EQ(parseGameConfig(serializeGameConfig(no_slice), &round_warnings).server_clamp,
              "no_slice");
    EXPECT_TRUE(round_warnings.empty());

    std::vector<std::string> bad_warnings;
    EXPECT_EQ(parseGameConfig("server_clamp = bogus\n", &bad_warnings).server_clamp, "none");
    EXPECT_EQ(bad_warnings.size(), 1u);  // one note per offending line (parseGameConfig contract)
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

// window_mode defaults to borderless (a fresh install fills the screen
// instead of dropping a small captured-mouse window onto a large desktop) and parses all three
// documented tokens.
TEST(GameConfigTest, WindowModeParsesAllThreeValuesAndDefaultsToBorderless) {
    std::vector<std::string> warnings;
    EXPECT_EQ(parseGameConfig("", &warnings).window_mode, "borderless");
    EXPECT_EQ(parseGameConfig("window_mode = borderless\n", &warnings).window_mode, "borderless");
    EXPECT_EQ(parseGameConfig("window_mode = fullscreen\n", &warnings).window_mode, "fullscreen");
    EXPECT_EQ(parseGameConfig("window_mode = windowed\n", &warnings).window_mode, "windowed");
    EXPECT_TRUE(warnings.empty());
}

TEST(GameConfigTest, WindowModeUnknownTokenWarnsAndKeepsTheDefault) {
    std::vector<std::string> warnings;
    GameConfig const config = parseGameConfig("window_mode = maximized\n", &warnings);
    EXPECT_EQ(config.window_mode, "borderless");
    ASSERT_EQ(warnings.size(), 1u);
    EXPECT_NE(warnings[0].find("window_mode"), std::string::npos);
}

TEST(GameConfigTest, WindowModeRoundTripsThroughTheGraphicsDomainForEachValue) {
    for (std::string const token : {"borderless", "fullscreen", "windowed"}) {
        GameConfig custom;
        custom.window_mode = token;
        DomainParseResult const result =
            parseGameConfigDomain(ConfigSection::k_graphics,
                                  serializeGameConfigDomain(ConfigSection::k_graphics, custom));
        EXPECT_TRUE(result.ok());
        EXPECT_TRUE(result.warnings.empty()) << (result.warnings.empty() ? "" : result.warnings[0]);
        EXPECT_EQ(result.config.window_mode, token) << token;
    }
}

// suit_model defaults to the generated meshes, parses the
// body and capsule tokens and rejects anything else like the other EnumFields.
TEST(GameConfigTest, SuitModelDefaultsToMeshAndParsesBodyAndCapsule) {
    std::vector<std::string> warnings;
    EXPECT_EQ(GameConfig{}.suit_model, "mesh");
    EXPECT_EQ(parseGameConfig("", &warnings).suit_model, "mesh");
    EXPECT_EQ(parseGameConfig("suit_model = capsule\n", &warnings).suit_model, "capsule");
    EXPECT_EQ(parseGameConfig("suit_model = body\n", &warnings).suit_model, "body");
    EXPECT_EQ(parseGameConfig("suit_model = mesh\n", &warnings).suit_model, "mesh");
    EXPECT_TRUE(warnings.empty());
}

TEST(GameConfigTest, SuitModelUnknownTokenWarnsAndKeepsTheDefault) {
    std::vector<std::string> warnings;
    GameConfig const config = parseGameConfig("suit_model = capsules\n", &warnings);
    EXPECT_EQ(config.suit_model, GameConfig{}.suit_model);
    ASSERT_EQ(warnings.size(), 1u);
    EXPECT_NE(warnings[0].find("suit_model"), std::string::npos);
}

TEST(GameConfigTest, SuitModelRoundTripsThroughTheGraphicsDomain) {
    for (std::string const token : {"body", "capsule", "mesh"}) {
        GameConfig custom;
        custom.suit_model = token;
        DomainParseResult const result =
            parseGameConfigDomain(ConfigSection::k_graphics,
                                  serializeGameConfigDomain(ConfigSection::k_graphics, custom));
        EXPECT_TRUE(result.ok());
        EXPECT_EQ(result.config.suit_model, token) << token;
    }
}

// self_view defaults to "med", parses every level token and rejects anything else.
TEST(GameConfigTest, SelfViewDefaultsToMedAndParsesEveryToken) {
    EXPECT_EQ(GameConfig{}.self_view, "med");
    for (std::string const token : {"no", "med", "high"}) {
        std::vector<std::string> warnings;
        EXPECT_EQ(parseGameConfig("self_view = " + token + "\n", &warnings).self_view, token);
        EXPECT_TRUE(warnings.empty()) << token;
    }
}

TEST(GameConfigTest, SelfViewUnknownTokenWarnsAndKeepsMed) {
    for (std::string const token : {"medium", "none", "low"}) {
        std::vector<std::string> warnings;
        GameConfig const config = parseGameConfig("self_view = " + token + "\n", &warnings);
        EXPECT_EQ(config.self_view, "med") << token;
        ASSERT_EQ(warnings.size(), 1u) << token;
        EXPECT_NE(warnings[0].find("self_view"), std::string::npos) << token;
    }
}

TEST(GameConfigTest, SelfViewRoundTripsThroughTheGraphicsDomain) {
    for (std::string const token : {"no", "med", "high"}) {
        GameConfig custom;
        custom.self_view = token;
        DomainParseResult const result =
            parseGameConfigDomain(ConfigSection::k_graphics,
                                  serializeGameConfigDomain(ConfigSection::k_graphics, custom));
        EXPECT_TRUE(result.ok());
        EXPECT_EQ(result.config.self_view, token) << token;
    }
}

TEST(GameConfigTest, ToggleViewBindingParsesAndDefaults) {
    std::vector<std::string> warnings;
    EXPECT_EQ(parseGameConfig("", &warnings).bind_toggle_view.primary, "C");
    EXPECT_TRUE(parseGameConfig("", &warnings).bind_toggle_view.secondary.empty());
    // Key-down-edge driven like the weapon slots, so keyboard names only.
    GameConfig const config = parseGameConfig("bind_toggle_view = X, Keypad 5\n", &warnings);
    EXPECT_EQ(config.bind_toggle_view.primary, "X");
    EXPECT_EQ(config.bind_toggle_view.secondary, "Keypad 5");
    EXPECT_TRUE(warnings.empty());
}

// The arm's throw binding, default F, independent of
// bind_fire.
TEST(GameConfigTest, BindThrowDefaultsToFAndParsesAnOverride) {
    std::vector<std::string> warnings;
    EXPECT_EQ(parseGameConfig("", &warnings).bind_throw.primary, "F");
    EXPECT_TRUE(parseGameConfig("", &warnings).bind_throw.secondary.empty());

    GameConfig const config = parseGameConfig("bind_throw = G, Keypad 1\n", &warnings);
    EXPECT_EQ(config.bind_throw.primary, "G");
    EXPECT_EQ(config.bind_throw.secondary, "Keypad 1");
    EXPECT_TRUE(warnings.empty());
}

// The melee ("always ready") binding parses an override independent of
// bind_fire/bind_throw.
TEST(GameConfigTest, BindMeleeParsesAnOverride) {
    std::vector<std::string> warnings;
    GameConfig const config = parseGameConfig("bind_melee = V, Keypad 2\n", &warnings);
    EXPECT_EQ(config.bind_melee.primary, "V");
    EXPECT_EQ(config.bind_melee.secondary, "Keypad 2");
    EXPECT_TRUE(warnings.empty());
}

// The trajectory preview and marker laser bindings, both held
// keys by default.
TEST(GameConfigTest, PreviewBindingsAndTogglesDefaultAndParse) {
    std::vector<std::string> warnings;
    GameConfig const defaults = parseGameConfig("", &warnings);
    EXPECT_EQ(defaults.bind_trajectory_preview.primary, "Left Alt");
    EXPECT_TRUE(defaults.bind_trajectory_preview.secondary.empty());
    EXPECT_FALSE(defaults.trajectory_preview_toggle);
    EXPECT_FALSE(defaults.marker_laser_toggle);

    GameConfig const config = parseGameConfig(
        "bind_trajectory_preview = X, Keypad 3\nbind_marker_laser = B\n"
        "trajectory_preview_toggle = true\nmarker_laser_toggle = true\n",
        &warnings);
    EXPECT_EQ(config.bind_trajectory_preview.primary, "X");
    EXPECT_EQ(config.bind_trajectory_preview.secondary, "Keypad 3");
    EXPECT_EQ(config.bind_marker_laser.primary, "B");
    EXPECT_TRUE(config.trajectory_preview_toggle);
    EXPECT_TRUE(config.marker_laser_toggle);
    EXPECT_TRUE(warnings.empty()) << (warnings.empty() ? std::string{} : warnings.front());
}

TEST(GameConfigTest, PreviewBindingsAndTogglesRoundTripThroughSerialize) {
    GameConfig custom;
    custom.bind_trajectory_preview.primary = "X";
    custom.bind_trajectory_preview.secondary = "Keypad 3";
    custom.bind_marker_laser.primary = "B";
    custom.trajectory_preview_toggle = true;
    custom.marker_laser_toggle = true;
    std::vector<std::string> warnings;
    GameConfig const round = parseGameConfig(serializeGameConfig(custom), &warnings);
    EXPECT_EQ(round.bind_trajectory_preview.primary, "X");
    EXPECT_EQ(round.bind_trajectory_preview.secondary, "Keypad 3");
    EXPECT_EQ(round.bind_marker_laser.primary, "B");
    EXPECT_TRUE(round.trajectory_preview_toggle);
    EXPECT_TRUE(round.marker_laser_toggle);
}

// The four time-scale bindings default to the keypad operators, no
// secondary, are input-domain descriptors and round-trip through the input domain.
TEST(GameConfigTest, TimeScaleBindingsDefaultToTheKeypadOperators) {
    GameConfig const defaults;
    EXPECT_EQ(defaults.bind_time_faster.primary, "Keypad +");
    EXPECT_EQ(defaults.bind_time_slower.primary, "Keypad -");
    EXPECT_EQ(defaults.bind_time_reset.primary, "Keypad *");
    EXPECT_EQ(defaults.bind_time_pause.primary, "Keypad /");
    for (GameConfig::Binding const* b : {&defaults.bind_time_faster, &defaults.bind_time_slower,
                                         &defaults.bind_time_reset, &defaults.bind_time_pause}) {
        EXPECT_TRUE(b->secondary.empty());
    }
}

TEST(GameConfigTest, TimeScaleBindingsRoundTripThroughTheInputDomain) {
    GameConfig custom;
    custom.bind_time_faster = GameConfig::Binding{"Page Up", "Keypad 9"};
    custom.bind_time_slower = GameConfig::Binding{"Page Down", ""};
    custom.bind_time_reset = GameConfig::Binding{"Home", ""};
    custom.bind_time_pause = GameConfig::Binding{"Pause", "End"};
    std::string const text = serializeGameConfigDomain(ConfigSection::k_input, custom);
    DomainParseResult const result = parseGameConfigDomain(ConfigSection::k_input, text);
    EXPECT_TRUE(result.ok());
    EXPECT_TRUE(result.warnings.empty());
    EXPECT_EQ(result.config.bind_time_faster.primary, "Page Up");
    EXPECT_EQ(result.config.bind_time_faster.secondary, "Keypad 9");
    EXPECT_EQ(result.config.bind_time_slower.primary, "Page Down");
    EXPECT_EQ(result.config.bind_time_reset.primary, "Home");
    EXPECT_EQ(result.config.bind_time_pause.primary, "Pause");
    EXPECT_EQ(result.config.bind_time_pause.secondary, "End");
}

// bind_loadout_1..9 default to Keypad 1..9, no secondary,
// are input-domain binding fields and parse an override.
std::array<GameConfig::Binding GameConfig::*, 9> const k_loadout_bindings = {
    &GameConfig::bind_loadout_1, &GameConfig::bind_loadout_2, &GameConfig::bind_loadout_3,
    &GameConfig::bind_loadout_4, &GameConfig::bind_loadout_5, &GameConfig::bind_loadout_6,
    &GameConfig::bind_loadout_7, &GameConfig::bind_loadout_8, &GameConfig::bind_loadout_9};

TEST(GameConfigTest, LoadoutPickBindingsDefaultToKeypadOneToNine) {
    GameConfig const defaults;
    for (int i = 1; i <= 9; ++i) {
        GameConfig::Binding const& b =
            defaults.*k_loadout_bindings[static_cast<std::size_t>(i - 1)];
        EXPECT_EQ(b.primary, "Keypad " + std::to_string(i)) << i;
        EXPECT_TRUE(b.secondary.empty()) << i;
    }
}

TEST(GameConfigTest, LoadoutPickBindingsAreInputDomainBindingFields) {
    auto const& descriptors = fieldDescriptors();
    for (int i = 1; i <= 9; ++i) {
        std::string const key = "bind_loadout_" + std::to_string(i);
        auto const it = std::find_if(descriptors.begin(), descriptors.end(),
                                     [&](FieldDescriptor const& f) { return f.key == key; });
        ASSERT_NE(it, descriptors.end()) << key << " missing from fieldDescriptors()";
        EXPECT_EQ(it->section, ConfigSection::k_input) << key;
        BindingField const* field = std::get_if<BindingField>(&it->spec);
        ASSERT_NE(field, nullptr) << key;
        EXPECT_EQ(field->member, k_loadout_bindings[static_cast<std::size_t>(i - 1)]) << key;
    }
}

TEST(GameConfigTest, LoadoutPickBindingParsesAnOverride) {
    std::vector<std::string> warnings;
    GameConfig const config = parseGameConfig("bind_loadout_3 = K\n", &warnings);
    EXPECT_TRUE(warnings.empty());
    EXPECT_EQ(config.bind_loadout_3.primary, "K");
    EXPECT_EQ(config.bind_loadout_4.primary, "Keypad 4") << "the others keep their defaults";
}

// The manual magazine reload binding parses an override independent of
// bind_fire/bind_throw/bind_melee.
TEST(GameConfigTest, BindReloadParsesAnOverride) {
    std::vector<std::string> warnings;
    GameConfig const config = parseGameConfig("bind_reload = T, Keypad 3\n", &warnings);
    EXPECT_EQ(config.bind_reload.primary, "T");
    EXPECT_EQ(config.bind_reload.secondary, "Keypad 3");
    EXPECT_TRUE(warnings.empty());
}

// dash_while_carrying, default false, parses 0/1 and round-trips through
// the input domain.
TEST(GameConfigTest, DashWhileCarryingDefaultsToFalseAndParsesTrueAndFalse) {
    std::vector<std::string> warnings;
    EXPECT_FALSE(parseGameConfig("", &warnings).dash_while_carrying);
    EXPECT_TRUE(warnings.empty());

    GameConfig const on = parseGameConfig("dash_while_carrying = true\n", &warnings);
    EXPECT_TRUE(warnings.empty());
    EXPECT_TRUE(on.dash_while_carrying);

    GameConfig const off = parseGameConfig("dash_while_carrying = false\n", &warnings);
    EXPECT_TRUE(warnings.empty());
    EXPECT_FALSE(off.dash_while_carrying);
}

TEST(GameConfigTest, DashWhileCarryingSerializesAndRoundTripsThroughTheInputDomain) {
    GameConfig custom;
    custom.dash_while_carrying = true;
    std::string const text = serializeGameConfigDomain(ConfigSection::k_input, custom);
    DomainParseResult const result = parseGameConfigDomain(ConfigSection::k_input, text);
    EXPECT_TRUE(result.ok());
    EXPECT_TRUE(result.warnings.empty());
    EXPECT_TRUE(result.config.dash_while_carrying);
}

TEST(GameConfigTest, MeleeDeployToggleMissingMeansFalse) {
    std::vector<std::string> warnings;
    EXPECT_FALSE(parseGameConfig("", &warnings).melee_deploy_toggle);
    EXPECT_TRUE(warnings.empty());
    DomainParseResult const result = parseGameConfigDomain(ConfigSection::k_input, "");
    EXPECT_FALSE(result.config.melee_deploy_toggle);
}

TEST(GameConfigTest, MeleeDeployToggleRoundTripsThroughTheInputDomain) {
    for (bool value : {true, false}) {
        GameConfig custom;
        custom.melee_deploy_toggle = value;
        std::string const text = serializeGameConfigDomain(ConfigSection::k_input, custom);
        DomainParseResult const result = parseGameConfigDomain(ConfigSection::k_input, text);
        EXPECT_TRUE(result.ok());
        EXPECT_TRUE(result.warnings.empty());
        EXPECT_EQ(result.config.melee_deploy_toggle, value);
    }
}

TEST(GameConfigTest, ToggleSliceViewBindingParsesAndDefaults) {
    std::vector<std::string> warnings;
    // Unbound by default; the player binds the side-switch key.
    EXPECT_TRUE(parseGameConfig("", &warnings).bind_toggle_slice_view.primary.empty());
    EXPECT_TRUE(parseGameConfig("", &warnings).bind_toggle_slice_view.secondary.empty());
    GameConfig const config = parseGameConfig("bind_toggle_slice_view = B, Keypad 6\n", &warnings);
    EXPECT_EQ(config.bind_toggle_slice_view.primary, "B");
    EXPECT_EQ(config.bind_toggle_slice_view.secondary, "Keypad 6");
    EXPECT_TRUE(warnings.empty());
}

TEST(GameConfigTest, VoiceMenuBindingDefaultsToVAndParsesAnOverride) {
    std::vector<std::string> warnings;
    GameConfig const defaults = parseGameConfig("", &warnings);
    EXPECT_EQ(defaults.bind_voice_menu.primary, "V");
    EXPECT_TRUE(defaults.bind_voice_menu.secondary.empty());
    GameConfig const config = parseGameConfig("bind_voice_menu = B, Keypad 7\n", &warnings);
    EXPECT_EQ(config.bind_voice_menu.primary, "B");
    EXPECT_EQ(config.bind_voice_menu.secondary, "Keypad 7");
    EXPECT_TRUE(warnings.empty());
    EXPECT_EQ(parseGameConfig(serializeGameConfig(config), &warnings).bind_voice_menu.primary, "B");
}

TEST(GameConfigTest, VoiceLineSoundPercentRoundTripsItsRangeAndRejectsOutOfRange) {
    GameConfig const defaults;
    EXPECT_EQ(defaults.voice_line_sound_percent, 100);
    for (int percent : {0, 37, 100}) {
        std::vector<std::string> warnings;
        GameConfig const parsed = parseGameConfig(
            "voice_line_sound_percent = " + std::to_string(percent) + "\n", &warnings);
        EXPECT_EQ(parsed.voice_line_sound_percent, percent);
        EXPECT_TRUE(warnings.empty()) << percent;
        EXPECT_EQ(parseGameConfig(serializeGameConfig(parsed), &warnings).voice_line_sound_percent,
                  percent);
    }
    for (std::string const bad : {"-1", "101", "loud"}) {
        std::vector<std::string> warnings;
        GameConfig const parsed =
            parseGameConfig("voice_line_sound_percent = " + bad + "\n", &warnings);
        EXPECT_EQ(parsed.voice_line_sound_percent, defaults.voice_line_sound_percent) << bad;
        EXPECT_FALSE(warnings.empty()) << bad;
    }
}

TEST(GameConfigTest, VoicePacksDefaultToTheStandinsAndParseANameEach) {
    EXPECT_EQ(GameConfig{}.voice_pack_deep, "standin_deep");
    EXPECT_EQ(GameConfig{}.voice_pack_core, "standin_core");
    EXPECT_EQ(GameConfig{}.voice_pack_merc, "standin_merc");
    std::vector<std::string> warnings;
    GameConfig const parsed = parseGameConfig(
        "voice_pack_deep = d\nvoice_pack_core = c\nvoice_pack_merc = m\n", &warnings);
    EXPECT_EQ(parsed.voice_pack_deep, "d");
    EXPECT_EQ(parsed.voice_pack_core, "c");
    EXPECT_EQ(parsed.voice_pack_merc, "m");
    EXPECT_TRUE(warnings.empty());
    GameConfig const again = parseGameConfig(serializeGameConfig(parsed), &warnings);
    EXPECT_EQ(again.voice_pack_deep, "d");
    EXPECT_EQ(again.voice_pack_core, "c");
    EXPECT_EQ(again.voice_pack_merc, "m");
}

TEST(GameConfigTest, TheOldSingleVoicePackKeyWarnsOnceAndKeepsTheThreeDefaults) {
    std::vector<std::string> warnings;
    GameConfig const parsed = parseGameConfig("voice_pack = mine\n", &warnings);
    EXPECT_EQ(warnings.size(), 1U);
    EXPECT_EQ(parsed.voice_pack_deep, GameConfig{}.voice_pack_deep);
    EXPECT_EQ(parsed.voice_pack_core, GameConfig{}.voice_pack_core);
    EXPECT_EQ(parsed.voice_pack_merc, GameConfig{}.voice_pack_merc);
}

TEST(GameConfigTest, FemaleVoicePacksDefaultToTheFemaleStandins) {
    GameConfig const defaults;
    EXPECT_EQ(defaults.voice_pack_deep_female, "standin_deep_female");
    EXPECT_EQ(defaults.voice_pack_core_female, "standin_core_female");
    EXPECT_EQ(defaults.voice_pack_merc_female, "standin_merc_female");
}

TEST(GameConfigTest, FemaleVoicePacksEachRoundTripAPackName) {
    std::vector<std::string> warnings;
    GameConfig const parsed = parseGameConfig(
        "voice_pack_deep_female = t2_fem1\nvoice_pack_core_female = t2_fem2\n"
        "voice_pack_merc_female = t2_fem3\n",
        &warnings);
    EXPECT_TRUE(warnings.empty());
    EXPECT_EQ(parsed.voice_pack_deep_female, "t2_fem1");
    EXPECT_EQ(parsed.voice_pack_core_female, "t2_fem2");
    EXPECT_EQ(parsed.voice_pack_merc_female, "t2_fem3");
    EXPECT_EQ(parsed.voice_pack_deep, GameConfig{}.voice_pack_deep);
    std::string const text = serializeGameConfig(parsed);
    GameConfig const again = parseGameConfig(text, &warnings);
    EXPECT_EQ(again.voice_pack_deep_female, "t2_fem1");
    EXPECT_EQ(again.voice_pack_core_female, "t2_fem2");
    EXPECT_EQ(again.voice_pack_merc_female, "t2_fem3");
    EXPECT_EQ(serializeGameConfig(again), text);
}

TEST(GameConfigTest, AMissingFemaleVoicePackKeyKeepsItsDefault) {
    std::vector<std::string> warnings;
    GameConfig const parsed = parseGameConfig("voice_pack_core_female = t2_fem1\n", &warnings);
    EXPECT_EQ(parsed.voice_pack_core_female, "t2_fem1");
    EXPECT_EQ(parsed.voice_pack_deep_female, GameConfig{}.voice_pack_deep_female);
    EXPECT_EQ(parsed.voice_pack_merc_female, GameConfig{}.voice_pack_merc_female);
}

TEST(GameConfigTest, FemaleVoicePackKeysAreSoundFieldsLikeTheMaleOnesWithHelp) {
    FieldDescriptor const* male = nullptr;
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.key == "voice_pack_deep") male = &field;
    }
    ASSERT_NE(male, nullptr);
    for (std::string_view const key :
         {"voice_pack_deep_female", "voice_pack_core_female", "voice_pack_merc_female"}) {
        FieldDescriptor const* female = nullptr;
        for (FieldDescriptor const& field : fieldDescriptors()) {
            if (field.key == key) female = &field;
        }
        ASSERT_NE(female, nullptr) << key;
        EXPECT_EQ(female->section, ConfigSection::k_sound) << key;
        EXPECT_EQ(female->section, male->section) << key;
        EXPECT_EQ(female->spec.index(), male->spec.index()) << key;
        EXPECT_FALSE(female->help.empty()) << key;
    }
}

TEST(GameConfigTest, VoiceLineSoundPercentIsAGraphicsIntFieldLikeTheOtherCueVolumes) {
    FieldDescriptor const* voice = nullptr;
    FieldDescriptor const* hit = nullptr;
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.key == "voice_line_sound_percent") voice = &field;
        if (field.key == "hit_sound_percent") hit = &field;
    }
    ASSERT_NE(voice, nullptr);
    ASSERT_NE(hit, nullptr);
    EXPECT_EQ(voice->section, hit->section);
    auto const* voice_int = std::get_if<IntField>(&voice->spec);
    auto const* hit_int = std::get_if<IntField>(&hit->spec);
    ASSERT_NE(voice_int, nullptr);
    ASSERT_NE(hit_int, nullptr);
    EXPECT_EQ(voice_int->min, hit_int->min);
    EXPECT_EQ(voice_int->max, hit_int->max);
}

// -- Weapon slot bindings ------------------

// Acceptance criteria: GameConfig{} defaults -- slot_1..4 = 1/Delete,
// 2/End, 3/PageDown, 4/Insert; melee and arm unbound; next/prev unbound too
// (the wheel is handed back to the renderer/FOV by default,
// see fov_test.cc's smoke case for what a bound wheel still does).
TEST(GameConfigTest, WeaponSlotBindingsDefaultPerDesign) {
    GameConfig const defaults;
    EXPECT_EQ(defaults.bind_weapon_slot_1.primary, "1");
    EXPECT_EQ(defaults.bind_weapon_slot_1.secondary, "Delete");
    EXPECT_EQ(defaults.bind_weapon_slot_2.primary, "2");
    EXPECT_EQ(defaults.bind_weapon_slot_2.secondary, "End");
    EXPECT_EQ(defaults.bind_weapon_slot_3.primary, "3");
    EXPECT_EQ(defaults.bind_weapon_slot_3.secondary, "PageDown");
    EXPECT_EQ(defaults.bind_weapon_slot_4.primary, "4");
    EXPECT_EQ(defaults.bind_weapon_slot_4.secondary, "Insert");
    EXPECT_TRUE(defaults.bind_weapon_slot_melee.primary.empty());
    EXPECT_TRUE(defaults.bind_weapon_slot_melee.secondary.empty());
    EXPECT_TRUE(defaults.bind_weapon_slot_arm.primary.empty());
    EXPECT_TRUE(defaults.bind_weapon_slot_arm.secondary.empty());
    EXPECT_TRUE(defaults.bind_weapon_next.primary.empty());
    EXPECT_TRUE(defaults.bind_weapon_next.secondary.empty());
    EXPECT_TRUE(defaults.bind_weapon_prev.primary.empty());
    EXPECT_TRUE(defaults.bind_weapon_prev.secondary.empty());
}

TEST(GameConfigTest, WeaponSlotBindingsParseOverrides) {
    std::vector<std::string> warnings;
    GameConfig const config = parseGameConfig(
        "bind_weapon_slot_1 = F1\n"
        "bind_weapon_slot_melee = Keypad 5\n"
        "bind_weapon_next = Mouse Wheel Up\n",
        &warnings);
    EXPECT_TRUE(warnings.empty());
    EXPECT_EQ(config.bind_weapon_slot_1.primary, "F1");
    EXPECT_EQ(config.bind_weapon_slot_melee.primary, "Keypad 5");
    EXPECT_EQ(config.bind_weapon_next.primary, "Mouse Wheel Up");
}

// -- Field of view ----------------------------------------

TEST(GameConfigTest, FovDefaultsAreOrderedAndTheOtherFovBindingsUnbound) {
    GameConfig const defaults;
    EXPECT_LE(defaults.fov_min_deg, defaults.fov_deg);
    EXPECT_LE(defaults.fov_deg, defaults.fov_max_deg);
    EXPECT_TRUE(defaults.bind_fov_hold_out.primary.empty());
    EXPECT_TRUE(defaults.bind_fov_hold_out.secondary.empty());
    EXPECT_TRUE(defaults.bind_fov_step_in.primary.empty());
    EXPECT_TRUE(defaults.bind_fov_step_out.primary.empty());
    EXPECT_TRUE(defaults.bind_fov_min.primary.empty());
    EXPECT_TRUE(defaults.bind_fov_max.primary.empty());
    EXPECT_TRUE(defaults.bind_fov_reset.primary.empty());
}

TEST(GameConfigTest, FovDegParsesAtTheHardBoundsAndWarnsJustOutsideThem) {
    std::vector<std::string> warnings;
    EXPECT_EQ(parseGameConfig("fov_deg = 10\n", &warnings).fov_deg, 10);
    EXPECT_TRUE(warnings.empty());
    EXPECT_EQ(parseGameConfig("fov_deg = 170\n", &warnings).fov_deg, 170);
    EXPECT_TRUE(warnings.empty());

    GameConfig const too_low = parseGameConfig("fov_deg = 9\n", &warnings);
    EXPECT_EQ(too_low.fov_deg, 90);  // default kept
    ASSERT_EQ(warnings.size(), 1u);
    warnings.clear();

    GameConfig const too_high = parseGameConfig("fov_deg = 171\n", &warnings);
    EXPECT_EQ(too_high.fov_deg, 90);
    EXPECT_EQ(warnings.size(), 1u);
}

// glow_percent is an integer in [0, 200], default 100; out-of-range or
// non-integer values keep the default and warn.
TEST(GameConfigTest, GlowPercentDefaultsTo100AndParsesItsBounds) {
    EXPECT_EQ(GameConfig{}.glow_percent, 100);
    std::vector<std::string> warnings;
    EXPECT_EQ(parseGameConfig("glow_percent = 0\n", &warnings).glow_percent, 0);
    EXPECT_EQ(parseGameConfig("glow_percent = 200\n", &warnings).glow_percent, 200);
    EXPECT_TRUE(warnings.empty());
}

TEST(GameConfigTest, GlowPercentOutOfRangeOrNonIntegerWarnsAndKeepsTheDefault) {
    for (std::string const bad : {"201", "-1", "abc"}) {
        std::vector<std::string> warnings;
        EXPECT_EQ(parseGameConfig("glow_percent = " + bad + "\n", &warnings).glow_percent, 100)
            << bad;
        EXPECT_EQ(warnings.size(), 1u) << bad;
    }
}

TEST(GameConfigTest, GlowPercentRoundTripsThroughSerializeGameConfig) {
    for (int const value : {0, 37, 200}) {
        GameConfig custom;
        custom.glow_percent = value;
        std::vector<std::string> warnings;
        GameConfig const round = parseGameConfig(serializeGameConfig(custom), &warnings);
        EXPECT_TRUE(warnings.empty()) << (warnings.empty() ? "" : warnings.front());
        EXPECT_EQ(round.glow_percent, value);
    }
}

// bounds_grid_distance_m is an integer in [0, 200] in the graphics section; out-of-range or
// non-integer values keep the default and warn.
TEST(GameConfigTest, BoundsGridDistanceOutOfRangeOrNonIntegerWarnsAndKeepsTheDefault) {
    for (std::string const bad : {"-1", "201", "abc", "12.5"}) {
        std::vector<std::string> warnings;
        EXPECT_EQ(parseGameConfig("bounds_grid_distance_m = " + bad + "\n", &warnings)
                      .bounds_grid_distance_m,
                  GameConfig{}.bounds_grid_distance_m)
            << bad;
        EXPECT_FALSE(warnings.empty()) << bad;
    }
}

TEST(GameConfigTest, BoundsGridDistanceRoundTripsThroughSerializeGameConfig) {
    for (int const value : {0, 50, 200}) {
        GameConfig custom;
        custom.bounds_grid_distance_m = value;
        std::vector<std::string> warnings;
        GameConfig const round = parseGameConfig(serializeGameConfig(custom), &warnings);
        EXPECT_TRUE(warnings.empty()) << (warnings.empty() ? "" : warnings.front());
        EXPECT_EQ(round.bounds_grid_distance_m, value);
    }
}

TEST(GameConfigTest, BoundsGridDistanceZeroIsAcceptedInTheGraphicsDomain) {
    DomainParseResult const graphics =
        parseGameConfigDomain(ConfigSection::k_graphics, "bounds_grid_distance_m = 0\n");
    EXPECT_TRUE(graphics.ok());
    EXPECT_TRUE(graphics.warnings.empty());
    EXPECT_EQ(graphics.config.bounds_grid_distance_m, 0);
}

TEST(GameConfigTest, BoundsGridDistanceIsAPlainVisibleGraphicsIntField) {
    FieldDescriptor const* found = nullptr;
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.key == "bounds_grid_distance_m") found = &field;
    }
    ASSERT_NE(found, nullptr);
    EXPECT_EQ(found->section, ConfigSection::k_graphics);
    EXPECT_FALSE(found->advanced);
    EXPECT_FALSE(found->hidden);
    auto const* spec = std::get_if<IntField>(&found->spec);
    ASSERT_NE(spec, nullptr);
    EXPECT_EQ(spec->min, 0);
    EXPECT_EQ(spec->max, 200);
}

// local_lights is an integer in [0, 128] in the graphics section; out-of-range or non-integer
// values keep the default and warn.
TEST(GameConfigTest, LocalLightsOutOfRangeNonIntegerOrEmptyWarnsAndKeepsTheDefault) {
    for (std::string const bad : {"-1", "129", "1.5", "abc", ""}) {
        std::vector<std::string> warnings;
        EXPECT_EQ(parseGameConfig("local_lights = " + bad + "\n", &warnings).local_lights,
                  GameConfig{}.local_lights)
            << bad;
        EXPECT_EQ(warnings.size(), 1u) << bad;
    }
}

TEST(GameConfigTest, LocalLightsRoundTripsThroughSerializeGameConfig) {
    GameConfig custom;
    custom.local_lights = GameConfig{}.local_lights == 5 ? 6 : 5;
    std::vector<std::string> warnings;
    GameConfig const round = parseGameConfig(serializeGameConfig(custom), &warnings);
    EXPECT_TRUE(warnings.empty()) << (warnings.empty() ? "" : warnings.front());
    EXPECT_EQ(round.local_lights, custom.local_lights);
}

TEST(GameConfigTest, LocalLightsIsAcceptedInAndRoundTripsThroughTheGraphicsDomain) {
    DomainParseResult const graphics =
        parseGameConfigDomain(ConfigSection::k_graphics, "local_lights = 128\n");
    EXPECT_TRUE(graphics.ok());
    EXPECT_TRUE(graphics.warnings.empty());
    EXPECT_EQ(graphics.config.local_lights, 128);
    std::string const text = serializeGameConfigDomain(ConfigSection::k_graphics, graphics.config);
    EXPECT_EQ(parseGameConfigDomain(ConfigSection::k_graphics, text).config.local_lights, 128)
        << text;
}

// max_players accepts k_max_players_limit; one more keeps the default and warns, like every
// other out-of-range int.
TEST(GameConfigTest, MaxPlayersAcceptsTheLimitAndRefusesOneMore) {
    DomainParseResult const at_limit = parseGameConfigDomain(
        ConfigSection::k_server, "max_players = " + std::to_string(k_max_players_limit) + "\n");
    EXPECT_TRUE(at_limit.ok());
    EXPECT_TRUE(at_limit.warnings.empty());
    EXPECT_EQ(at_limit.config.max_players, k_max_players_limit);

    DomainParseResult const past_limit = parseGameConfigDomain(
        ConfigSection::k_server, "max_players = " + std::to_string(k_max_players_limit + 1) + "\n");
    EXPECT_EQ(past_limit.config.max_players, GameConfig{}.max_players);
    EXPECT_EQ(past_limit.warnings.size(), 1u);
}

TEST(GameConfigTest, LocalLightsIsAPlainVisibleGraphicsIntFieldFromZeroTo128) {
    FieldDescriptor const* found = nullptr;
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.key == "local_lights") found = &field;
    }
    ASSERT_NE(found, nullptr);
    EXPECT_EQ(found->section, ConfigSection::k_graphics);
    EXPECT_FALSE(found->advanced);
    EXPECT_FALSE(found->hidden);
    auto const* spec = std::get_if<IntField>(&found->spec);
    ASSERT_NE(spec, nullptr);
    EXPECT_EQ(spec->min, 0);
    EXPECT_EQ(spec->max, 128);
}

// first_person_tilt_percent is an integer in [0, 100]; out-of-range or
// non-integer values keep the default and warn.
TEST(GameConfigTest, FirstPersonTiltPercentParsesItsBounds) {
    std::vector<std::string> warnings;
    EXPECT_EQ(
        parseGameConfig("first_person_tilt_percent = 0\n", &warnings).first_person_tilt_percent, 0);
    EXPECT_EQ(
        parseGameConfig("first_person_tilt_percent = 100\n", &warnings).first_person_tilt_percent,
        100);
    EXPECT_TRUE(warnings.empty());
    int const def = GameConfig{}.first_person_tilt_percent;
    EXPECT_GE(def, 0);
    EXPECT_LE(def, 100);
}

TEST(GameConfigTest, FirstPersonTiltPercentOutOfRangeOrNonIntegerWarnsAndKeepsTheDefault) {
    int const def = GameConfig{}.first_person_tilt_percent;
    for (std::string const bad : {"101", "-1", "abc"}) {
        std::vector<std::string> warnings;
        EXPECT_EQ(parseGameConfig("first_person_tilt_percent = " + bad + "\n", &warnings)
                      .first_person_tilt_percent,
                  def)
            << bad;
        EXPECT_EQ(warnings.size(), 1u) << bad;
    }
}

TEST(GameConfigTest, FirstPersonTiltPercentRoundTripsAndIsAGameKey) {
    for (int const value : {0, 57, 100}) {
        GameConfig custom;
        custom.first_person_tilt_percent = value;
        std::vector<std::string> warnings;
        GameConfig const round = parseGameConfig(serializeGameConfig(custom), &warnings);
        EXPECT_TRUE(warnings.empty()) << (warnings.empty() ? "" : warnings.front());
        EXPECT_EQ(round.first_person_tilt_percent, value);
    }
    EXPECT_EQ(parseGameConfigDomain(ConfigSection::k_game, "first_person_tilt_percent = 7\n")
                  .config.first_person_tilt_percent,
              7);
}

TEST(GameConfigTest, FovTransitionMsZeroParsesAsInstant) {
    std::vector<std::string> warnings;
    EXPECT_EQ(parseGameConfig("fov_transition_ms = 0\n", &warnings).fov_transition_ms, 0);
    EXPECT_TRUE(warnings.empty());
}

TEST(GameConfigTest, FovStepDegZeroWarnsAndKeepsTheDefault) {
    std::vector<std::string> warnings;
    GameConfig const config = parseGameConfig("fov_step_deg = 0\n", &warnings);
    EXPECT_EQ(config.fov_step_deg, 5);
    ASSERT_EQ(warnings.size(), 1u);
    EXPECT_NE(warnings[0].find("fov_step_deg"), std::string::npos);
}

TEST(GameConfigTest, FovFieldsRoundTripThroughSerializeGameConfig) {
    GameConfig custom;
    custom.fov_min_deg = 50;
    custom.fov_deg = 80;
    custom.fov_max_deg = 100;
    custom.fov_step_deg = 10;
    custom.fov_transition_ms = 250;
    custom.bind_fov_hold_in = {"T", ""};
    custom.bind_fov_hold_out = {"Y", ""};
    custom.bind_fov_step_in = {"Mouse Wheel Up", ""};
    custom.bind_fov_step_out = {"Mouse Wheel Down", ""};
    custom.bind_fov_min = {"V", ""};
    custom.bind_fov_max = {"B", ""};
    custom.bind_fov_reset = {"G", ""};

    std::vector<std::string> warnings;
    GameConfig const round = parseGameConfig(serializeGameConfig(custom), &warnings);
    EXPECT_TRUE(warnings.empty()) << (warnings.empty() ? "" : warnings.front());
    EXPECT_EQ(round.fov_min_deg, 50);
    EXPECT_EQ(round.fov_deg, 80);
    EXPECT_EQ(round.fov_max_deg, 100);
    EXPECT_EQ(round.fov_step_deg, 10);
    EXPECT_EQ(round.fov_transition_ms, 250);
    EXPECT_EQ(round.bind_fov_hold_in.primary, "T");
    EXPECT_EQ(round.bind_fov_hold_out.primary, "Y");
    EXPECT_EQ(round.bind_fov_step_in.primary, "Mouse Wheel Up");
    EXPECT_EQ(round.bind_fov_step_out.primary, "Mouse Wheel Down");
    EXPECT_EQ(round.bind_fov_min.primary, "V");
    EXPECT_EQ(round.bind_fov_max.primary, "B");
    EXPECT_EQ(round.bind_fov_reset.primary, "G");
}

// Acceptance criteria: fieldDescriptors() has rows bind_weapon_slot_1..4,
// bind_weapon_slot_melee, bind_weapon_slot_arm and no bind_weapon_1..5.
TEST(GameConfigTest, DescriptorTableHasRenamedWeaponSlotKeysNotTheOldOnes) {
    auto const& descriptors = fieldDescriptors();
    auto const has_key = [&](std::string_view key) {
        return std::any_of(descriptors.begin(), descriptors.end(),
                           [&](FieldDescriptor const& f) { return f.key == key; });
    };
    for (std::string_view key :
         {"bind_weapon_slot_1", "bind_weapon_slot_2", "bind_weapon_slot_3", "bind_weapon_slot_4",
          "bind_weapon_slot_melee", "bind_weapon_slot_arm"}) {
        EXPECT_TRUE(has_key(key)) << key << " missing from fieldDescriptors()";
    }
    for (std::string_view key :
         {"bind_weapon_1", "bind_weapon_2", "bind_weapon_3", "bind_weapon_4", "bind_weapon_5"}) {
        EXPECT_FALSE(has_key(key)) << key << " should no longer be a descriptor";
    }
}

// Acceptance criteria: "parsing a line bind_weapon_1 = 1 yields the
// unknown-key warning" -- a stale key is just another unknown key, a soft
// warning that leaves the field at its default, never a hard error and never
// silently adopted by a same-named field.
TEST(GameConfigTest, StaleBindWeapon1KeyWarnsAsUnknown) {
    GameConfig const defaults;
    std::vector<std::string> warnings;
    GameConfig const config = parseGameConfig("bind_weapon_1 = 1\n", &warnings);
    ASSERT_EQ(warnings.size(), 1u);
    EXPECT_NE(warnings[0].find("bind_weapon_1"), std::string::npos);
    EXPECT_EQ(config.bind_weapon_slot_1.primary, defaults.bind_weapon_slot_1.primary);
    EXPECT_EQ(config.bind_weapon_slot_1.secondary, defaults.bind_weapon_slot_1.secondary);
}

// bind_spawn_now is gone; a leftover line in an old
// file is just another unknown key (soft warning, nothing else changes).
TEST(GameConfigTest, LeftoverBindSpawnNowWarnsAsUnknown) {
    std::vector<std::string> warnings;
    GameConfig const config = parseGameConfig("bind_spawn_now = Return\n", &warnings);
    ASSERT_EQ(warnings.size(), 1u);
    EXPECT_NE(warnings[0].find("bind_spawn_now"), std::string::npos);
    EXPECT_EQ(serializeGameConfig(config), serializeGameConfig(GameConfig{}));
    EXPECT_EQ(serializeGameConfig(config).find("bind_spawn_now"), std::string::npos);
    DomainParseResult const domain =
        parseGameConfigDomain(ConfigSection::k_input, "bind_spawn_now = Return\n");
    EXPECT_TRUE(domain.ok());
    EXPECT_TRUE(domain.errors.empty());
    EXPECT_EQ(domain.warnings.size(), 1u);
}

TEST(GameConfigTest, MouseFovScalingDefaultsOnParsesOffAndRoundTrips) {
    EXPECT_TRUE(GameConfig{}.mouse_fov_scaling);
    std::vector<std::string> warnings;
    EXPECT_TRUE(parseGameConfig("", &warnings).mouse_fov_scaling);
    GameConfig const off = parseGameConfig("mouse_fov_scaling = false\n", &warnings);
    EXPECT_TRUE(warnings.empty()) << (warnings.empty() ? std::string{} : warnings.front());
    EXPECT_FALSE(off.mouse_fov_scaling);
    EXPECT_FALSE(parseGameConfig(serializeGameConfig(off), &warnings).mouse_fov_scaling);
    EXPECT_TRUE(warnings.empty());
}

TEST(GameConfigTest, MouseFovScalingLivesInTheInputDomain) {
    GameConfig off;
    off.mouse_fov_scaling = false;
    DomainParseResult const input = parseGameConfigDomain(
        ConfigSection::k_input, serializeGameConfigDomain(ConfigSection::k_input, off));
    EXPECT_TRUE(input.ok());
    EXPECT_TRUE(input.warnings.empty());
    EXPECT_FALSE(input.config.mouse_fov_scaling);
    DomainParseResult const graphics =
        parseGameConfigDomain(ConfigSection::k_graphics, "mouse_fov_scaling = false\n");
    EXPECT_FALSE(graphics.errors.empty());
}

TEST(GameConfigTest, PlayerUidParsesAsOpaqueTextAndConvertsToItsWireValue) {
    std::vector<std::string> warnings;
    EXPECT_TRUE(parseGameConfig("", &warnings).player_uid.empty());  // absent by default
    GameConfig const config = parseGameConfig("player_uid = deadbeefcafef00d\n", &warnings);
    EXPECT_EQ(config.player_uid, "deadbeefcafef00d");
    EXPECT_TRUE(warnings.empty());

    EXPECT_EQ(parsePlayerUid("deadbeefcafef00d"), 0xDEADBEEFCAFEF00DULL);
    EXPECT_EQ(parsePlayerUid("DEADBEEFCAFEF00D"), 0xDEADBEEFCAFEF00DULL);  // case-insensitive
    // Absent/malformed never throws -- both fall back to 0 ("no stable
    // identity"), never blocking a join.
    EXPECT_EQ(parsePlayerUid(""), 0u);
    EXPECT_EQ(parsePlayerUid("not hex!"), 0u);
    EXPECT_EQ(parsePlayerUid("deadbeefcafef00d1"), 0u);  // 17 chars, too long
}

// -- Hidden fields ----------------------------------

TEST(GameConfigTest, PlayerUidIsTheOnlyHiddenDescriptor) {
    int hidden_count = 0;
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.hidden) {
            ++hidden_count;
            EXPECT_EQ(field.key, "player_uid");
        }
    }
    EXPECT_EQ(hidden_count, 1) << "player_uid must be the only hidden field";
}

TEST(GameConfigTest, ConfigSchemaJsonMarksPlayerUidHiddenAndNothingElse) {
    std::string const schema = configSchemaJson();
    std::size_t const uid_pos = schema.find("\"key\":\"player_uid\"");
    ASSERT_NE(uid_pos, std::string::npos) << schema;
    std::size_t const next_key_pos = schema.find("\"key\":\"", uid_pos + 1);
    std::string const uid_object = schema.substr(
        uid_pos, next_key_pos == std::string::npos ? std::string::npos : next_key_pos - uid_pos);
    EXPECT_NE(uid_object.find("\"hidden\":true"), std::string::npos)
        << "player_uid's own schema entry does not carry \"hidden\":true: " << uid_object;

    std::size_t hidden_true_count = 0;
    for (std::size_t pos = schema.find("\"hidden\":true"); pos != std::string::npos;
         pos = schema.find("\"hidden\":true", pos + 1)) {
        ++hidden_true_count;
    }
    EXPECT_EQ(hidden_true_count, 1u) << "exactly one field may carry \"hidden\":true: " << schema;
}

TEST(GameConfigTest, HiddenPlayerUidStillSerializesAndParsesInThePlayerDomain) {
    GameConfig custom;
    custom.player_uid = "0123456789abcdef";
    std::string const text = serializeGameConfigDomain(ConfigSection::k_player, custom);
    EXPECT_NE(text.find("player_uid = 0123456789abcdef"), std::string::npos) << text;
    DomainParseResult const result = parseGameConfigDomain(ConfigSection::k_player, text);
    EXPECT_TRUE(result.ok());
    EXPECT_TRUE(result.warnings.empty()) << (result.warnings.empty() ? "" : result.warnings[0]);
    EXPECT_EQ(result.config.player_uid, "0123456789abcdef");
}

// -- Advanced fields ---------------------------------

// The 58 keys FieldDescriptor::advanced's own doc lists ("exactly these 58 keys, no others").
TEST(GameConfigTest, ExactlyTheListedKeysAreAdvanced) {
    std::set<std::string_view> const expected = {
        "tutorial_completed",
        "auto_close_spawn_screen",
        "simulated_ping_ms",
        "spectator_fly_speed_mps",
        "spectator_fly_boost",
        "spectator_flyto_max_speed_mps",
        "spectator_flyto_accel_mps2",
        "spectator_flyto_turn_dps",
        "glow_percent",
        "third_1_distance_m",
        "third_1_height_m",
        "third_1_side_m",
        "third_2_distance_m",
        "third_2_height_m",
        "third_2_side_m",
        "third_3_distance_m",
        "third_3_height_m",
        "third_3_side_m",
        "fov_step_deg",
        "fov_transition_ms",
        "dash_double_tap_ms",
        "dash_while_carrying",
        "spawn_reservation_distance_m",
        "ctf_overtime_min",
        "bot_team",
        "upnp",
        "net_port",
        "admin_password",
        "spectator_delay_s",
        "color_own_team",
        "color_own_team_percent",
        "color_own_player",
        "color_own_player_percent",
        "color_own_effect",
        "color_own_effect_percent",
        "color_own_projectile",
        "color_own_projectile_percent",
        "color_enemy_team",
        "color_enemy_team_percent",
        "color_enemy_player",
        "color_enemy_player_percent",
        "color_enemy_effect",
        "color_enemy_effect_percent",
        "color_enemy_projectile",
        "color_enemy_projectile_percent",
        "server_clamp",
        "max_spectators",
        "team_count",
        "bots",
        "respawn_delay_s",
        "suit_cap_light",
        "suit_cap_medium",
        "suit_cap_heavy",
        "flag_return_s",
        "flag_kill_holder",
        "flag_kill_others",
        "flag_hold_score",
        "replay_fidelity",
    };
    std::set<std::string_view> advanced;
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.advanced) advanced.insert(field.key);
    }
    EXPECT_EQ(advanced, expected);
}

// The schema object text for `key`: from its "key" entry up to the next field's.
std::string schemaObjectFor(std::string const& schema, std::string const& key) {
    std::size_t const pos = schema.find("\"key\":\"" + key + "\"");
    if (pos == std::string::npos) return {};
    std::size_t const next = schema.find("\"key\":\"", pos + 1);
    return schema.substr(pos, next == std::string::npos ? std::string::npos : next - pos);
}

TEST(GameConfigTest, ConfigSchemaJsonMarksAnAdvancedFieldAdvanced) {
    std::string const object = schemaObjectFor(configSchemaJson(), "glow_percent");
    ASSERT_FALSE(object.empty());
    EXPECT_NE(object.find("\"advanced\":true"), std::string::npos) << object;
}

TEST(GameConfigTest, ConfigSchemaJsonLeavesAPlainFieldWithoutAdvanced) {
    std::string const object = schemaObjectFor(configSchemaJson(), "mouse_dpi");
    ASSERT_FALSE(object.empty());
    EXPECT_EQ(object.find("\"advanced\""), std::string::npos) << object;
}

TEST(GameConfigTest, ConfigSchemaJsonLocalLightsHasItsBoundsAndNoAdvancedMark) {
    std::string const object = schemaObjectFor(configSchemaJson(), "local_lights");
    ASSERT_FALSE(object.empty());
    EXPECT_EQ(object.find("\"advanced\""), std::string::npos) << object;
    EXPECT_NE(object.find("\"min\":0"), std::string::npos) << object;
    EXPECT_NE(object.find("\"max\":128"), std::string::npos) << object;
}

TEST(GameConfigTest, ConfigSchemaJsonBoundsGridDistanceIsAPlainIntFromZeroTo200) {
    std::string const object = schemaObjectFor(configSchemaJson(), "bounds_grid_distance_m");
    ASSERT_FALSE(object.empty());
    EXPECT_EQ(object.find("\"advanced\""), std::string::npos) << object;
    EXPECT_NE(object.find("\"kind\":\"int\""), std::string::npos) << object;
    EXPECT_NE(object.find("\"min\":0"), std::string::npos) << object;
    EXPECT_NE(object.find("\"max\":200"), std::string::npos) << object;
    EXPECT_NE(object.find("\"default\":" + std::to_string(GameConfig{}.bounds_grid_distance_m)),
              std::string::npos)
        << object;
}

TEST(GameConfigTest, ConfigSchemaJsonCarriesOneAdvancedMarkPerAdvancedField) {
    std::size_t advanced_fields = 0;
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.advanced) ++advanced_fields;
    }
    std::string const schema = configSchemaJson();
    std::size_t marks = 0;
    for (std::size_t pos = schema.find("\"advanced\":true"); pos != std::string::npos;
         pos = schema.find("\"advanced\":true", pos + 1)) {
        ++marks;
    }
    EXPECT_EQ(marks, advanced_fields);
}

TEST(GameConfigTest, AdvancedFieldsStillRoundTripThroughTheirDomainFiles) {
    DomainParseResult const graphics =
        parseGameConfigDomain(ConfigSection::k_graphics, "glow_percent = 0\n");
    EXPECT_TRUE(graphics.ok());
    EXPECT_TRUE(graphics.warnings.empty());
    EXPECT_EQ(graphics.config.glow_percent, 0);
    std::string const graphics_text =
        serializeGameConfigDomain(ConfigSection::k_graphics, graphics.config);
    EXPECT_EQ(parseGameConfigDomain(ConfigSection::k_graphics, graphics_text).config.glow_percent,
              0)
        << graphics_text;

    DomainParseResult const server =
        parseGameConfigDomain(ConfigSection::k_server, "net_port = 7778\n");
    EXPECT_TRUE(server.ok());
    EXPECT_TRUE(server.warnings.empty());
    EXPECT_EQ(server.config.net_port, 7778);
    std::string const server_text =
        serializeGameConfigDomain(ConfigSection::k_server, server.config);
    EXPECT_EQ(parseGameConfigDomain(ConfigSection::k_server, server_text).config.net_port, 7778)
        << server_text;
}

// -- generatePlayerUid ----------------

TEST(GameConfigTest, GeneratePlayerUidIsSixteenLowercaseHexDigitsAndVariesBetweenCalls) {
    std::string const a = generatePlayerUid();
    std::string const b = generatePlayerUid();
    EXPECT_EQ(a.size(), 16u) << a;
    for (char c : a) {
        EXPECT_TRUE((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f')) << a;
    }
    EXPECT_NE(a, b) << "two calls must not return the same value in practice";
    EXPECT_NE(parsePlayerUid(a), 0u) << "must parse to a non-zero number unless the draw was 0";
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

// -- Per-domain named configs --------------------------------

std::string tempPath(char const* name) {
    char const* tmp = std::getenv("TEST_TMPDIR");
    return std::string(tmp != nullptr ? tmp : "/tmp") + "/" + name;
}

void removeAllIfExists(std::string const& path) {
    std::error_code ec;
    std::filesystem::remove_all(path, ec);
}

TEST(GameConfigTest, ConfigSectionNameRoundTrips) {
    for (ConfigSection const section : allConfigSections()) {
        std::optional<ConfigSection> const round =
            configSectionFromName(configSectionName(section));
        ASSERT_TRUE(round.has_value());
        EXPECT_EQ(*round, section);
    }
    EXPECT_FALSE(configSectionFromName("nonsense").has_value());
    EXPECT_FALSE(configSectionFromName("audio").has_value());
    EXPECT_FALSE(configSectionFromName("").has_value());
}

TEST(GameConfigTest, AllConfigSectionsAreNineDistinctTokensInCanonicalOrder) {
    std::vector<std::string_view> names;
    for (ConfigSection const section : allConfigSections()) {
        names.push_back(configSectionName(section));
    }
    std::vector<std::string_view> const canonical = {
        "player", "game", "graphics", "sound", "hud", "input", "loadouts", "recording", "server"};
    EXPECT_EQ(names, canonical);
}

// Keys the ConfigSection doc assigns to the game, sound and recording domains, plus a few that
// stayed behind in player and graphics.
TEST(GameConfigTest, MovedKeysLiveInTheirDocumentedDomain) {
    std::map<std::string_view, ConfigSection> const expected = {
        {"player_name", ConfigSection::k_player},
        {"tutorial_completed", ConfigSection::k_player},
        {"color_scheme", ConfigSection::k_game},
        {"color_own_team", ConfigSection::k_game},
        {"color_enemy_projectile_percent", ConfigSection::k_game},
        {"speed_unit", ConfigSection::k_game},
        {"kill_cam", ConfigSection::k_game},
        {"fov_deg", ConfigSection::k_game},
        {"view_mode", ConfigSection::k_game},
        {"first_person_tilt_percent", ConfigSection::k_game},
        {"third_2_side_m", ConfigSection::k_game},
        {"spectator_fly_boost", ConfigSection::k_game},
        {"window_width", ConfigSection::k_graphics},
        {"render_mode", ConfigSection::k_graphics},
        {"master_volume_percent", ConfigSection::k_sound},
        {"hit_sound_percent", ConfigSection::k_sound},
        {"client_record_replays", ConfigSection::k_recording},
        {"replay_ring", ConfigSection::k_recording},
        {"spectator_rewind_buffer", ConfigSection::k_recording},
    };
    std::map<std::string_view, ConfigSection> found;
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (expected.contains(field.key)) found[field.key] = field.section;
    }
    EXPECT_EQ(found, expected);
}

TEST(GameConfigTest, AGameOrSoundKeyInPlayerTextIsAnErrorNamingKeyAndBothDomains) {
    std::vector<std::pair<std::string, ConfigSection>> const cases = {
        {"kill_cam = false", ConfigSection::k_game},
        {"master_volume_percent = 10", ConfigSection::k_sound}};
    for (auto const& [line, home] : cases) {
        SCOPED_TRACE(line);
        std::string const key = line.substr(0, line.find(' '));
        DomainParseResult const result =
            parseGameConfigDomain(ConfigSection::k_player, "player_name = Zed\n" + line + "\n");
        ASSERT_EQ(result.errors.size(), 1u);
        std::string const& error = result.errors[0];
        EXPECT_NE(error.find(key), std::string::npos) << error;
        EXPECT_NE(error.find(configSectionName(ConfigSection::k_player)), std::string::npos)
            << error;
        EXPECT_NE(error.find(configSectionName(home)), std::string::npos) << error;
        EXPECT_EQ(result.config.player_name, "Zed");
    }
}

TEST(GameConfigTest, IsValidConfigNameGrammar) {
    EXPECT_TRUE(isValidConfigName("default"));
    EXPECT_TRUE(isValidConfigName("my-name_2"));
    EXPECT_TRUE(isValidConfigName("a"));
    EXPECT_FALSE(isValidConfigName(""));
    EXPECT_FALSE(isValidConfigName("Default"));   // no uppercase
    EXPECT_FALSE(isValidConfigName("_leading"));  // must start a-z0-9
    EXPECT_FALSE(isValidConfigName("with space"));
    EXPECT_FALSE(isValidConfigName(std::string(33, 'a')));  // > 32 chars
    EXPECT_TRUE(isValidConfigName(std::string(32, 'a')));   // exactly 32 ok
}

TEST(GameConfigTest, DomainFileNameFormat) {
    EXPECT_EQ(domainFileName("myname", ConfigSection::k_input), "myname.input.cfg");
    EXPECT_EQ(domainFileName("default", ConfigSection::k_graphics), "default.graphics.cfg");
}

TEST(GameConfigTest, DomainRoundTripEveryDomain) {
    GameConfig custom;
    custom.window_width = 1600;
    custom.window_height = 900;
    custom.max_render_fps = 144.5;
    custom.render_mode = "3d";
    custom.view_mode = "first";
    custom.player_name = "Custom Name";
    custom.player_color_r = 10;
    custom.player_color_g = 20;
    custom.player_color_b = 30;
    custom.effect_color_r = 40;
    custom.effect_color_g = 50;
    custom.effect_color_b = 60;
    custom.map_path = "maps/custom.map.ubd";
    custom.net_port = 1234;
    custom.server_name = "custom server";
    custom.max_players = 16;
    custom.server_clamp = "y0";
    custom.mouse_dpi = 1600;
    custom.mouse_cm_per_360 = 24.5;
    custom.bind_move_left = {"J", "H"};

    for (ConfigSection const section : allConfigSections()) {
        std::string const text = serializeGameConfigDomain(section, custom);
        DomainParseResult const result = parseGameConfigDomain(section, text);
        EXPECT_TRUE(result.ok());
        EXPECT_TRUE(result.warnings.empty()) << (result.warnings.empty() ? "" : result.warnings[0]);
        EXPECT_TRUE(result.errors.empty()) << (result.errors.empty() ? "" : result.errors[0]);
    }
    // Spot-check a couple of domains actually carried the custom values.
    DomainParseResult const graphics = parseGameConfigDomain(
        ConfigSection::k_graphics, serializeGameConfigDomain(ConfigSection::k_graphics, custom));
    EXPECT_EQ(graphics.config.window_width, 1600);
    EXPECT_EQ(graphics.config.render_mode, "3d");
    DomainParseResult const input = parseGameConfigDomain(
        ConfigSection::k_input, serializeGameConfigDomain(ConfigSection::k_input, custom));
    EXPECT_EQ(input.config.bind_move_left.primary, "J");
    EXPECT_EQ(input.config.bind_move_left.secondary, "H");
    EXPECT_EQ(input.config.mouse_dpi, 1600);
    EXPECT_DOUBLE_EQ(input.config.mouse_cm_per_360, 24.5);
}

TEST(GameConfigTest, BindThrowRoundTripsThroughTheInputDomain) {
    GameConfig custom;
    custom.bind_throw = {"G", ""};
    DomainParseResult const result = parseGameConfigDomain(
        ConfigSection::k_input, serializeGameConfigDomain(ConfigSection::k_input, custom));
    EXPECT_TRUE(result.ok());
    EXPECT_TRUE(result.warnings.empty()) << (result.warnings.empty() ? "" : result.warnings[0]);
    EXPECT_EQ(result.config.bind_throw.primary, "G");
    EXPECT_TRUE(result.config.bind_throw.secondary.empty());
}

TEST(GameConfigTest, BindReloadRoundTripsThroughTheInputDomain) {
    GameConfig custom;
    custom.bind_reload = {"T", ""};
    DomainParseResult const result = parseGameConfigDomain(
        ConfigSection::k_input, serializeGameConfigDomain(ConfigSection::k_input, custom));
    EXPECT_TRUE(result.ok());
    EXPECT_TRUE(result.warnings.empty()) << (result.warnings.empty() ? "" : result.warnings[0]);
    EXPECT_EQ(result.config.bind_reload.primary, "T");
    EXPECT_TRUE(result.config.bind_reload.secondary.empty());
}

TEST(GameConfigTest, DomainParseRejectsCrossDomainKeyAsHardError) {
    DomainParseResult const result =
        parseGameConfigDomain(ConfigSection::k_input, "window_width = 999\n");
    EXPECT_FALSE(result.ok());
    ASSERT_EQ(result.errors.size(), 1u);
    EXPECT_NE(result.errors[0].find("window_width"), std::string::npos);
    EXPECT_TRUE(result.warnings.empty());
    // The rejected field keeps the base's (here: default's) value.
    EXPECT_EQ(result.config.window_width, 1280);
}

TEST(GameConfigTest, DomainParseStillWarnsAndDefaultsOnGenuinelyUnknownKey) {
    DomainParseResult const result =
        parseGameConfigDomain(ConfigSection::k_graphics, "mystery_knob = 42\n");
    EXPECT_TRUE(result.ok());  // unknown key is a soft warning, not a hard error
    EXPECT_TRUE(result.errors.empty());
    ASSERT_EQ(result.warnings.size(), 1u);
}

// -- Loadouts domain -----------------------------

TEST(GameConfigTest, LoadoutSuitFieldParses) {
    std::vector<std::string> warnings;
    GameConfig const config = parseGameConfig("loadout_2_suit = heavy\n", &warnings);
    EXPECT_EQ(config.loadout_2_suit, "heavy");
    EXPECT_TRUE(warnings.empty());
}

// A weapon-slot value the tables never installed as a choice (a typo, or a
// hand-edited file naming a weapon that doesn't exist) warns and the field
// keeps its default -- the same soft-fail rule as any other enum field.
TEST(GameConfigTest, LoadoutWeaponSlotBadTokenWarnsAndKeepsDefault) {
    GameConfig const defaults;
    std::vector<std::string> warnings;
    GameConfig const config = parseGameConfig("loadout_2_weapon_2 = frobnicator\n", &warnings);
    EXPECT_EQ(config.loadout_2_weapon_2, defaults.loadout_2_weapon_2);
    ASSERT_EQ(warnings.size(), 1u);
    EXPECT_NE(warnings[0].find("loadout_2_weapon_2"), std::string::npos);
}

// The seeded defaults (9 loadouts x 6 fields) survive a domain serialize ->
// parse round trip with no warnings -- what configs/default.loadouts.cfg's
// own seeding depends on.
TEST(GameConfigTest, LoadoutsDomainRoundTripsItsSeededDefaults) {
    GameConfig const defaults;
    std::string const text = serializeGameConfigDomain(ConfigSection::k_loadouts, defaults);
    DomainParseResult const result = parseGameConfigDomain(ConfigSection::k_loadouts, text);
    EXPECT_TRUE(result.ok());
    EXPECT_TRUE(result.warnings.empty()) << (result.warnings.empty() ? "" : result.warnings[0]);
    EXPECT_EQ(result.config.loadout_1_name, defaults.loadout_1_name);
    EXPECT_EQ(result.config.loadout_1_suit, defaults.loadout_1_suit);
    EXPECT_EQ(result.config.loadout_3_suit, defaults.loadout_3_suit);
    EXPECT_EQ(result.config.loadout_3_weapon_4, defaults.loadout_3_weapon_4);
    EXPECT_EQ(result.config.loadout_9_name, defaults.loadout_9_name);
    EXPECT_EQ(result.config.loadout_9_weapon_3, defaults.loadout_9_weapon_3);
    // The re-serialized round trip is byte-for-byte the same text.
    EXPECT_EQ(serializeGameConfigDomain(ConfigSection::k_loadouts, result.config), text);
}

// Same hard-error rule as every other domain (DomainParseRejectsCrossDomainKeyAsHardError
// above), exercised for .loadouts.cfg specifically: a key belonging to a
// different domain must not silently land in a hand-edited loadouts file.
TEST(GameConfigTest, LoadoutsDomainRejectsCrossDomainKeyAsHardError) {
    DomainParseResult const result =
        parseGameConfigDomain(ConfigSection::k_loadouts, "window_width = 999\n");
    EXPECT_FALSE(result.ok());
    ASSERT_EQ(result.errors.size(), 1u);
    EXPECT_NE(result.errors[0].find("window_width"), std::string::npos);
    EXPECT_TRUE(result.warnings.empty());
}

// -- loadout weapon-slot keys
// --------------------------------------------------------

TEST(GameConfigTest, LoadoutsDomainParsesTheNumberedWeaponKeys) {
    std::string const text =
        "loadout_4_weapon_1 = shotgun\n"
        "loadout_4_weapon_2 = chaingun_s\n"
        "loadout_4_weapon_3 = disc_launcher_m\n"
        "loadout_4_weapon_4 = mortar\n";
    DomainParseResult const result = parseGameConfigDomain(ConfigSection::k_loadouts, text);
    EXPECT_TRUE(result.ok());
    EXPECT_TRUE(result.warnings.empty()) << (result.warnings.empty() ? "" : result.warnings[0]);
    EXPECT_EQ(result.config.loadout_4_weapon_1, "shotgun");
    EXPECT_EQ(result.config.loadout_4_weapon_2, "chaingun_s");
    EXPECT_EQ(result.config.loadout_4_weapon_3, "disc_launcher_m");
    EXPECT_EQ(result.config.loadout_4_weapon_4, "mortar");
}

// A key naming no field is an unknown key whatever it looks like: one warning, no value applied.
TEST(GameConfigTest, ALoadoutKeyNamingNoFieldIsAnUnknownKey) {
    GameConfig const defaults;
    DomainParseResult const result =
        parseGameConfigDomain(ConfigSection::k_loadouts, "loadout_4_sidearm = mortar\n");
    EXPECT_TRUE(result.ok());
    ASSERT_EQ(result.warnings.size(), 1u);
    EXPECT_NE(result.warnings[0].find("unknown key"), std::string::npos) << result.warnings[0];
    EXPECT_EQ(result.config.loadout_4_weapon_1, defaults.loadout_4_weapon_1);
}

// -- HUD domain --------------------------------------

// hud_element_3 = "type=fps anchor=top-left offset=8,28" (the plan's own test-contract example)
// survives a domain serialize -> parse round trip untouched.
TEST(GameConfigTest, HudElementFieldRoundTripsThroughTheDomain) {
    GameConfig custom;
    custom.hud_element_3 = "type=fps anchor=top-left offset=8,28";
    DomainParseResult const result = parseGameConfigDomain(
        ConfigSection::k_hud, serializeGameConfigDomain(ConfigSection::k_hud, custom));
    EXPECT_TRUE(result.ok());
    EXPECT_TRUE(result.warnings.empty()) << (result.warnings.empty() ? "" : result.warnings[0]);
    EXPECT_EQ(result.config.hud_element_3, "type=fps anchor=top-left offset=8,28");
}

// Same hard-error rule as every other domain (DomainParseRejectsCrossDomainKeyAsHardError /
// LoadoutsDomainRejectsCrossDomainKeyAsHardError above), exercised for .hud.cfg specifically: a key
// belonging to a different domain must not silently land in a hand-edited hud file.
TEST(GameConfigTest, HudDomainRejectsCrossDomainKeyAsHardError) {
    DomainParseResult const result =
        parseGameConfigDomain(ConfigSection::k_hud, "window_width = 999\n");
    EXPECT_FALSE(result.ok());
    ASSERT_EQ(result.errors.size(), 1u);
    EXPECT_NE(result.errors[0].find("window_width"), std::string::npos);
    EXPECT_TRUE(result.warnings.empty());
}

// The seeded defaults (hud_element_1..64) survive a domain serialize -> parse round trip with no
// warnings -- what configs/default.hud.cfg's own seeding depends on.
TEST(GameConfigTest, HudDomainRoundTripsItsSeededDefaults) {
    GameConfig const defaults;
    std::string const text = serializeGameConfigDomain(ConfigSection::k_hud, defaults);
    DomainParseResult const result = parseGameConfigDomain(ConfigSection::k_hud, text);
    EXPECT_TRUE(result.ok());
    EXPECT_TRUE(result.warnings.empty()) << (result.warnings.empty() ? "" : result.warnings[0]);
    EXPECT_EQ(result.config.hud_element_1, defaults.hud_element_1);
    EXPECT_EQ(result.config.hud_element_11, defaults.hud_element_11);
    EXPECT_EQ(result.config.hud_element_64, defaults.hud_element_64);
    // The re-serialized round trip is byte-for-byte the same text.
    EXPECT_EQ(serializeGameConfigDomain(ConfigSection::k_hud, result.config), text);
}

// game_config.hpp cannot depend on `render` (a world-only leaf), so
// GameConfig::hud_element_1..64's literal defaults are a SEPARATE, independently-written copy of
// render::defaultHudLines()'s text (see game_config.hpp's own comment above hud_element_1). This is
// the one place both sides are checked against each other line for line -- if they ever drift, a
// fresh install's `default.hud.cfg` (seeded from defaultHudLines, per the plan) would silently
// disagree with what a fresh GameConfig{} itself carries in memory before any file is read.
TEST(GameConfigTest, SeededHudDefaultsMatchDefaultHudLinesLineForLine) {
    GameConfig const defaults;
    std::array<std::string, 64> const expected = render::defaultHudLines();
    std::array<std::string GameConfig::*, 64> const members = {
        &GameConfig::hud_element_1,  &GameConfig::hud_element_2,  &GameConfig::hud_element_3,
        &GameConfig::hud_element_4,  &GameConfig::hud_element_5,  &GameConfig::hud_element_6,
        &GameConfig::hud_element_7,  &GameConfig::hud_element_8,  &GameConfig::hud_element_9,
        &GameConfig::hud_element_10, &GameConfig::hud_element_11, &GameConfig::hud_element_12,
        &GameConfig::hud_element_13, &GameConfig::hud_element_14, &GameConfig::hud_element_15,
        &GameConfig::hud_element_16, &GameConfig::hud_element_17, &GameConfig::hud_element_18,
        &GameConfig::hud_element_19, &GameConfig::hud_element_20, &GameConfig::hud_element_21,
        &GameConfig::hud_element_22, &GameConfig::hud_element_23, &GameConfig::hud_element_24,
        &GameConfig::hud_element_25, &GameConfig::hud_element_26, &GameConfig::hud_element_27,
        &GameConfig::hud_element_28, &GameConfig::hud_element_29, &GameConfig::hud_element_30,
        &GameConfig::hud_element_31, &GameConfig::hud_element_32, &GameConfig::hud_element_33,
        &GameConfig::hud_element_34, &GameConfig::hud_element_35, &GameConfig::hud_element_36,
        &GameConfig::hud_element_37, &GameConfig::hud_element_38, &GameConfig::hud_element_39,
        &GameConfig::hud_element_40, &GameConfig::hud_element_41, &GameConfig::hud_element_42,
        &GameConfig::hud_element_43, &GameConfig::hud_element_44, &GameConfig::hud_element_45,
        &GameConfig::hud_element_46, &GameConfig::hud_element_47, &GameConfig::hud_element_48,
        &GameConfig::hud_element_49, &GameConfig::hud_element_50, &GameConfig::hud_element_51,
        &GameConfig::hud_element_52, &GameConfig::hud_element_53, &GameConfig::hud_element_54,
        &GameConfig::hud_element_55, &GameConfig::hud_element_56, &GameConfig::hud_element_57,
        &GameConfig::hud_element_58, &GameConfig::hud_element_59, &GameConfig::hud_element_60,
        &GameConfig::hud_element_61, &GameConfig::hud_element_62, &GameConfig::hud_element_63,
        &GameConfig::hud_element_64,
    };
    for (std::size_t i = 0; i < members.size(); ++i) {
        EXPECT_EQ(defaults.*members[i], expected[i]) << "hud_element_" << (i + 1);
    }
}

TEST(GameConfigTest, EnsureConfigDirOnAnExistingDirOnlyAddsTheMissingGraphicsPresets) {
    std::string const dir = tempPath("config_dir_noop");
    removeAllIfExists(dir);
    std::filesystem::create_directories(dir);
    std::string const kept_path = dir + "/" + domainFileName("low", ConfigSection::k_graphics);
    {
        std::ofstream kept(kept_path);
        kept << "glow_percent = 7\n";
    }
    EXPECT_NE(ensureConfigDir(dir).find("seeded 2 graphics preset"), std::string::npos);
    std::ifstream kept(kept_path);
    std::ostringstream kept_text;
    kept_text << kept.rdbuf();
    EXPECT_EQ(kept_text.str(), "glow_percent = 7\n");
    for (std::string_view const name : {"medium", "high"}) {
        std::ifstream file(dir + "/" +
                           domainFileName(std::string(name), ConfigSection::k_graphics));
        std::ostringstream text;
        text << file.rdbuf();
        EXPECT_EQ(text.str(), *graphicsPresetFileText(name)) << name;
    }
    EXPECT_FALSE(std::filesystem::exists(dir + "/active.cfg"));
    EXPECT_FALSE(
        std::filesystem::exists(dir + "/" + domainFileName("default", ConfigSection::k_game)));
    EXPECT_EQ(ensureConfigDir(dir), "");
}

TEST(GameConfigTest, ReadConfigDomainFileHasNoTextForAMissingGraphicsPreset) {
    std::string const dir = tempPath("config_dir_missing_preset");
    removeAllIfExists(dir);
    std::filesystem::create_directories(dir);
    for (std::string_view const name : k_graphics_preset_names) {
        EXPECT_EQ(readConfigDomainFile(dir, std::string(name), ConfigSection::k_graphics),
                  std::nullopt)
            << name;
    }
}

TEST(GameConfigTest, EnsureConfigDirSeedsDefaultsOnFreshCheckout) {
    std::string const dir = tempPath("config_dir_fresh");
    removeAllIfExists(dir);

    std::string const note = ensureConfigDir(dir);
    EXPECT_NE(note.find("seeded"), std::string::npos);
    for (ConfigSection const domain : allConfigSections()) {
        EXPECT_TRUE(std::filesystem::exists(dir + "/" + domainFileName("default", domain)));
    }
    EXPECT_FALSE(std::filesystem::exists(dir + "/active.cfg"));
    for (std::string_view const name : k_graphics_preset_names) {
        EXPECT_TRUE(std::filesystem::exists(
            dir + "/" + domainFileName(std::string(name), ConfigSection::k_graphics)))
            << name;
    }

    // The crosshair file is not a config domain (no active.cfg entry, no schema fields) but
    // ensureConfigDir seeds it alongside the nine domain files on a fresh checkout.
    std::string const crosshair_path = dir + "/" + crosshairFileName("default");
    ASSERT_TRUE(std::filesystem::exists(crosshair_path));
    std::ifstream crosshair_file(crosshair_path);
    std::ostringstream crosshair_text;
    crosshair_text << crosshair_file.rdbuf();
    EXPECT_EQ(crosshair_text.str(), defaultCrosshairFileText());

    std::vector<std::string> warnings;
    GameConfig const merged = loadGameConfigFromDomains(dir, &warnings);
    EXPECT_TRUE(warnings.empty());
    // player_uid is the one field a fresh load does NOT leave at its literal
    // default: an empty uid is minted for the run, but never written into the
    // read-only default player file.
    EXPECT_FALSE(merged.player_uid.empty()) << "a first run must mint a uid for the session";
    EXPECT_EQ(merged.player_uid.size(), 16u);
    GameConfig defaults;
    defaults.player_uid = merged.player_uid;
    EXPECT_EQ(serializeGameConfig(merged), serializeGameConfig(defaults));

    std::ifstream player_file(dir + "/" + domainFileName("default", ConfigSection::k_player));
    std::ostringstream player_text;
    player_text << player_file.rdbuf();
    EXPECT_EQ(player_text.str().find(merged.player_uid), std::string::npos)
        << "the default player file must not receive the minted uid";
}

TEST(GameConfigTest, LoadingWithDefaultSelectedLeavesEveryDefaultFileUntouched) {
    std::string const dir = tempPath("config_dir_default_load_readonly");
    removeAllIfExists(dir);
    ASSERT_FALSE(ensureConfigDir(dir).empty());

    auto const snapshot = [&] {
        std::map<std::string, std::string> files;
        for (auto const& entry : std::filesystem::directory_iterator(dir)) {
            std::ifstream in(entry.path());
            std::ostringstream text;
            text << in.rdbuf();
            files[entry.path().filename().string()] = text.str();
        }
        return files;
    };
    auto const before = snapshot();
    GameConfig const first = loadGameConfigFromDomains(dir);
    EXPECT_FALSE(first.player_uid.empty());
    GameConfig const second = loadGameConfigFromDomains(dir);
    EXPECT_FALSE(second.player_uid.empty());
    EXPECT_EQ(snapshot(), before) << "loading must not write any file while default is selected";
}

TEST(GameConfigTest, EnsureNamedConfigFilesRefusesTheProtectedName) {
    std::string const dir = tempPath("config_dir_ensure_named_protected");
    removeAllIfExists(dir);
    EXPECT_EQ(ensureNamedConfigFiles(dir, std::string(k_protected_config_name)), 0);
    for (ConfigSection const domain : allConfigSections()) {
        EXPECT_FALSE(std::filesystem::exists(dir + "/" + domainFileName("default", domain)));
    }
}

// -- Key-level writes (withConfigKeyValue, writeConfigKey) --

TEST(WithConfigKeyValueTest, ReplacesTheKeysLineAndKeepsEveryOtherLine) {
    std::string const text =
        "# comment\nwindow_width = 800\n  window_mode =  fullscreen \nvsync = true\n";
    EXPECT_EQ(withConfigKeyValue(text, "window_mode", "windowed"),
              "# comment\nwindow_width = 800\nwindow_mode = windowed\nvsync = true\n");
}

TEST(WithConfigKeyValueTest, AppendsAMissingKey) {
    EXPECT_EQ(withConfigKeyValue("vsync = true", "window_mode", "windowed"),
              "vsync = true\nwindow_mode = windowed\n");
    EXPECT_EQ(withConfigKeyValue("", "window_mode", "windowed"), "window_mode = windowed\n");
}

TEST(WithConfigKeyValueTest, CommentsAndSimilarKeysAreNotTheKey) {
    std::string const text = "# window_mode = fullscreen\nwindow_mode_x = 1\n";
    EXPECT_EQ(withConfigKeyValue(text, "window_mode", "windowed"),
              text + "window_mode = windowed\n");
}

TEST(WithConfigKeyValueTest, ARepeatedKeyIsSetOnce) {
    EXPECT_EQ(withConfigKeyValue("a = 1\nwindow_mode = x\nb = 2\nwindow_mode = y\n", "window_mode",
                                 "windowed"),
              "a = 1\nwindow_mode = windowed\nb = 2\n");
}

// A key-level write changes only that key: every other graphics field of the file reads back as
// it was written, whatever a caller holds in memory.
TEST(WriteConfigKeyTest, ChangesOnlyTheKeyInTheFile) {
    std::string const dir = tempPath("config_dir_write_key");
    removeAllIfExists(dir);
    std::filesystem::create_directories(dir);
    GameConfig on_disk;
    on_disk.window_width = GameConfig{}.window_width + 64;
    on_disk.window_mode = "fullscreen";
    std::ofstream(dir + "/" + domainFileName("mine", ConfigSection::k_graphics))
        << serializeGameConfigDomain(ConfigSection::k_graphics, on_disk);
    ASSERT_TRUE(writeConfigKey(dir, "mine", ConfigSection::k_graphics, "window_mode", "windowed"));
    GameConfig const read_back = loadGameConfigNamedSet(dir, "mine");
    EXPECT_EQ(read_back.window_mode, "windowed");
    EXPECT_EQ(read_back.window_width, on_disk.window_width);
}

TEST(WriteConfigKeyTest, AMissingFileStartsFromTheDefaultFile) {
    std::string const dir = tempPath("config_dir_write_key_missing");
    removeAllIfExists(dir);
    std::filesystem::create_directories(dir);
    GameConfig default_graphics;
    default_graphics.window_width = GameConfig{}.window_width + 128;
    std::ofstream(dir + "/" + domainFileName("default", ConfigSection::k_graphics))
        << serializeGameConfigDomain(ConfigSection::k_graphics, default_graphics);
    ASSERT_TRUE(writeConfigKey(dir, "mine", ConfigSection::k_graphics, "window_mode", "windowed"));
    GameConfig const read_back = loadGameConfigNamedSet(dir, "mine");
    EXPECT_EQ(read_back.window_mode, "windowed");
    EXPECT_EQ(read_back.window_width, default_graphics.window_width);
}

TEST(WriteConfigKeyTest, ReadOnlyAndInvalidNamesWriteNothing) {
    std::string const dir = tempPath("config_dir_write_key_refused");
    removeAllIfExists(dir);
    EXPECT_FALSE(
        writeConfigKey(dir, "default", ConfigSection::k_graphics, "window_mode", "windowed"));
    EXPECT_FALSE(
        writeConfigKey(dir, "tutorial", ConfigSection::k_loadouts, "loadout_1_suit", "light"));
    EXPECT_FALSE(
        writeConfigKey(dir, "Bad Name", ConfigSection::k_graphics, "window_mode", "windowed"));
    EXPECT_FALSE(std::filesystem::exists(dir));
}

// -- `--config <name>` write-through (writeActiveSelectionForName) ----------

TEST(GameConfigTest, WriteActiveSelectionForNameSelectsEveryDomain) {
    std::string const dir = tempPath("config_dir_write_through");
    removeAllIfExists(dir);
    std::filesystem::create_directories(dir);
    EXPECT_TRUE(writeActiveSelectionForName(dir, "myset"));
    std::map<ConfigSection, std::string> const selection = readActiveSelection(dir);
    for (ConfigSection const domain : allConfigSections()) EXPECT_EQ(selection.at(domain), "myset");
}

// A typo must never destroy the user's existing selection.
TEST(GameConfigTest, WriteActiveSelectionForNameRejectsInvalidNameAndLeavesActiveCfgUntouched) {
    std::string const dir = tempPath("config_dir_write_through_invalid");
    removeAllIfExists(dir);
    std::filesystem::create_directories(dir);
    std::map<ConfigSection, std::string> original;
    for (ConfigSection const domain : allConfigSections()) original[domain] = "preexisting";
    writeActiveSelection(dir, original);

    EXPECT_FALSE(writeActiveSelectionForName(dir, "Not Valid!"));
    std::map<ConfigSection, std::string> const selection = readActiveSelection(dir);
    for (ConfigSection const domain : allConfigSections()) {
        EXPECT_EQ(selection.at(domain), "preexisting");
    }
}

// The write-through, then a normal load through active.cfg, resolves every
// domain to the same named config -- the whole point of `--config <name>`.
TEST(GameConfigTest, ActiveSelectionForNameLoadsSameNameForAllDomains) {
    std::string const dir = tempPath("config_dir_override");
    removeAllIfExists(dir);
    std::filesystem::create_directories(dir);
    GameConfig custom;
    custom.player_name = "Override Name";
    for (ConfigSection const domain : allConfigSections()) {
        {
            std::ofstream file(dir + "/" + domainFileName("myset", domain), std::ios::trunc);
            file << serializeGameConfigDomain(domain, custom);
        }
    }
    ASSERT_TRUE(writeActiveSelectionForName(dir, "myset"));
    std::vector<std::string> warnings;
    GameConfig const loaded = loadGameConfigFromDomains(dir, &warnings);
    EXPECT_TRUE(warnings.empty());
    EXPECT_EQ(loaded.player_name, "Override Name");
}

// A domain the write-through names but that has no file of its own falls
// back to default.<domain>.cfg rather than dropping straight to schema
// defaults.
TEST(GameConfigTest, ActiveSelectionForNameFallsBackToDefaultDomainFile) {
    std::string const dir = tempPath("config_dir_override_fallback_default");
    removeAllIfExists(dir);
    std::filesystem::create_directories(dir);
    // Every domain except graphics has a "myset" file; graphics only has a
    // "default" file (with a marker value), so the load must fall back to it
    // for that one domain.
    for (ConfigSection const domain : allConfigSections()) {
        if (domain == ConfigSection::k_graphics) continue;
        {
            std::ofstream file(dir + "/" + domainFileName("myset", domain), std::ios::trunc);
            file << serializeGameConfigDomain(domain, GameConfig{});
        }
    }
    {
        GameConfig marker;
        marker.window_width = 999;
        std::ofstream default_graphics(
            dir + "/" + domainFileName("default", ConfigSection::k_graphics), std::ios::trunc);
        default_graphics << serializeGameConfigDomain(ConfigSection::k_graphics, marker);
    }
    ASSERT_TRUE(writeActiveSelectionForName(dir, "myset"));

    std::vector<std::string> warnings;
    GameConfig const loaded = loadGameConfigFromDomains(dir, &warnings);
    EXPECT_EQ(loaded.window_width, 999);
    ASSERT_EQ(warnings.size(), 1u);
    EXPECT_NE(warnings[0].find("falling back"), std::string::npos);
}

// Neither the named file nor default.<domain>.cfg exists: the domain is left
// at schema defaults, same as before this fallback existed.
TEST(GameConfigTest, ActiveSelectionForNameFallsBackToSchemaDefaultsWhenDefaultAlsoMissing) {
    std::string const dir = tempPath("config_dir_override_fallback_schema");
    removeAllIfExists(dir);
    std::filesystem::create_directories(dir);
    for (ConfigSection const domain : allConfigSections()) {
        if (domain == ConfigSection::k_graphics) continue;
        {
            std::ofstream file(dir + "/" + domainFileName("myset", domain), std::ios::trunc);
            file << serializeGameConfigDomain(domain, GameConfig{});
        }
    }
    ASSERT_TRUE(writeActiveSelectionForName(dir, "myset"));

    std::vector<std::string> warnings;
    GameConfig const loaded = loadGameConfigFromDomains(dir, &warnings);
    EXPECT_EQ(loaded.window_width, 1280);  // schema default, unchanged
    ASSERT_EQ(warnings.size(), 1u);
    EXPECT_NE(warnings[0].find("schema defaults"), std::string::npos);
}

// An invalid name in active.cfg (e.g. a hand-edited file -- writeActiveSelection
// itself doesn't validate) degrades straight to "default" -- exercised through
// loadGameConfigFromDomains, not just the isValidConfigName predicate, so the
// whole path is covered end to end.
TEST(GameConfigTest, InvalidActiveSelectionNameDegradesToDefault) {
    std::string const dir = tempPath("config_dir_override_invalid_name");
    removeAllIfExists(dir);
    std::filesystem::create_directories(dir);
    GameConfig marker;
    marker.window_width = 777;
    for (ConfigSection const domain : allConfigSections()) {
        {
            std::ofstream file(dir + "/" + domainFileName("default", domain), std::ios::trunc);
            file << serializeGameConfigDomain(domain, marker);
        }
    }
    std::map<ConfigSection, std::string> selection;
    for (ConfigSection const domain : allConfigSections()) selection[domain] = "Not Valid!";
    writeActiveSelection(dir, selection);

    std::vector<std::string> warnings;
    GameConfig const loaded = loadGameConfigFromDomains(dir, &warnings);
    EXPECT_EQ(loaded.window_width, 777);
    // One warning per domain for the invalid name -- no second warning, since
    // "default" resolves cleanly on the first try.
    EXPECT_EQ(warnings.size(), allConfigSections().size());
    for (std::string const& w : warnings) EXPECT_NE(w.find("invalid name"), std::string::npos);
}

// The active.cfg-selected path gets the same fallback rule as the explicit
// override: a selected name whose file vanished still tries default.<domain>
// before giving up.
TEST(GameConfigTest, ActiveSelectionFallsBackToDefaultDomainFile) {
    std::string const dir = tempPath("config_dir_active_fallback");
    removeAllIfExists(dir);
    std::filesystem::create_directories(dir);
    std::map<ConfigSection, std::string> selection;
    for (ConfigSection const domain : allConfigSections()) selection[domain] = "default";
    selection[ConfigSection::k_graphics] = "gone";  // selected but never written
    writeActiveSelection(dir, selection);

    {
        GameConfig marker;
        marker.window_width = 555;
        std::ofstream default_graphics(
            dir + "/" + domainFileName("default", ConfigSection::k_graphics), std::ios::trunc);
        default_graphics << serializeGameConfigDomain(ConfigSection::k_graphics, marker);
    }
    for (ConfigSection const domain : allConfigSections()) {
        if (domain == ConfigSection::k_graphics) continue;
        {
            std::ofstream file(dir + "/" + domainFileName("default", domain), std::ios::trunc);
            file << serializeGameConfigDomain(domain, GameConfig{});
        }
    }

    std::vector<std::string> warnings;
    GameConfig const loaded = loadGameConfigFromDomains(dir, &warnings);
    EXPECT_EQ(loaded.window_width, 555);
    ASSERT_EQ(warnings.size(), 1u);
    EXPECT_NE(warnings[0].find("falling back"), std::string::npos);
}

// The point of `--config <name>`: two fresh named configs (neither with a
// player.cfg of its own yet, both falling back to default.player.cfg for
// every OTHER field) must not end up sharing default's player_uid -- each
// mints and persists its own, distinct and stable across a reload.
TEST(GameConfigTest, DistinctNamedConfigsGetDistinctStablePlayerUids) {
    std::string const dir = tempPath("config_dir_distinct_uids");
    removeAllIfExists(dir);
    std::filesystem::create_directories(dir);
    // default.player.cfg already has a REAL (non-empty) uid, same as any
    // established setup -- the bug this guards against only shows up once
    // default has something an empty-uid check alone wouldn't re-mint.
    {
        GameConfig default_seed;
        default_seed.player_uid = "deadbeefcafef00d";
        std::ofstream file(dir + "/" + domainFileName("default", ConfigSection::k_player),
                           std::ios::trunc);
        file << serializeGameConfigDomain(ConfigSection::k_player, default_seed);
    }

    ASSERT_TRUE(writeActiveSelectionForName(dir, "alice"));
    std::vector<std::string> alice_warnings;
    GameConfig const alice_first = loadGameConfigFromDomains(dir, &alice_warnings);
    ASSERT_FALSE(alice_first.player_uid.empty());
    EXPECT_TRUE(
        std::filesystem::exists(dir + "/" + domainFileName("alice", ConfigSection::k_player)))
        << "a name that fell back to default.player.cfg must persist its OWN uid file";

    ASSERT_TRUE(writeActiveSelectionForName(dir, "bob"));
    std::vector<std::string> bob_warnings;
    GameConfig const bob_first = loadGameConfigFromDomains(dir, &bob_warnings);
    ASSERT_FALSE(bob_first.player_uid.empty());

    EXPECT_NE(alice_first.player_uid, bob_first.player_uid);
    EXPECT_NE(alice_first.player_uid, "deadbeefcafef00d");
    EXPECT_NE(bob_first.player_uid, "deadbeefcafef00d");

    // Stable on a second load of each name: re-resolving "alice" now finds
    // alice.player.cfg directly (no fallback), so its uid must not change.
    ASSERT_TRUE(writeActiveSelectionForName(dir, "alice"));
    std::vector<std::string> alice_warnings2;
    GameConfig const alice_second = loadGameConfigFromDomains(dir, &alice_warnings2);
    EXPECT_EQ(alice_second.player_uid, alice_first.player_uid);

    ASSERT_TRUE(writeActiveSelectionForName(dir, "bob"));
    std::vector<std::string> bob_warnings2;
    GameConfig const bob_second = loadGameConfigFromDomains(dir, &bob_warnings2);
    EXPECT_EQ(bob_second.player_uid, bob_first.player_uid);
}

TEST(GameConfigTest, ActiveSelectionDefaultsWhenFileMissingOrPartial) {
    std::string const dir = tempPath("config_dir_active_partial");
    removeAllIfExists(dir);
    std::filesystem::create_directories(dir);
    // Missing entirely: every domain defaults to "default".
    std::map<ConfigSection, std::string> const missing = readActiveSelection(dir);
    for (ConfigSection const domain : allConfigSections()) EXPECT_EQ(missing.at(domain), "default");

    // Partial: only input is overridden.
    {
        std::ofstream file(dir + "/active.cfg", std::ios::trunc);
        file << "input = myname\n";
    }
    std::map<ConfigSection, std::string> const partial = readActiveSelection(dir);
    EXPECT_EQ(partial.at(ConfigSection::k_input), "myname");
    EXPECT_EQ(partial.at(ConfigSection::k_graphics), "default");

    // writeActiveSelection round-trips.
    writeActiveSelection(dir, partial);
    EXPECT_EQ(readActiveSelection(dir).at(ConfigSection::k_input), "myname");
}

TEST(GameConfigTest, DiscoverConfigNamesFindsMatchingDomainOnly) {
    std::string const dir = tempPath("config_dir_discover");
    removeAllIfExists(dir);
    std::filesystem::create_directories(dir);
    std::ofstream(dir + "/myname.input.cfg", std::ios::trunc) << "";
    std::ofstream(dir + "/BadName.input.cfg", std::ios::trunc) << "";   // invalid grammar: skipped
    std::ofstream(dir + "/other.graphics.cfg", std::ios::trunc) << "";  // different domain

    std::vector<std::string> const names = discoverConfigNames(dir, ConfigSection::k_input);
    EXPECT_NE(std::find(names.begin(), names.end(), "default"), names.end());
    EXPECT_NE(std::find(names.begin(), names.end(), "myname"), names.end());
    EXPECT_EQ(std::find(names.begin(), names.end(), "BadName"), names.end());
    EXPECT_EQ(std::find(names.begin(), names.end(), "other"), names.end());
}

// The compiled fallback hosts ctf on dangerous_crossing_ta with no bots
// (map_path_resolution_smoke_test loads the map).
TEST(GameConfigTest, DefaultMatchIsCtfWithNoBots) {
    GameConfig const config;
    EXPECT_EQ(config.game_mode, "ctf");
    EXPECT_EQ(config.map_path, "dangerous_crossing_ta");
    EXPECT_EQ(config.bots, 0);
    EXPECT_EQ(modeRulesFromConfig(config).kind, ModeKind::k_ctf);
}

// The compiled map_path is a bare catalogue stem: no directory, no map suffix, so mapFilePath
// turns it into a catalogue path whose stem is the value itself.
TEST(GameConfigTest, DefaultMapPathIsABareStem) {
    std::string const value = GameConfig{}.map_path;
    ASSERT_FALSE(value.empty());
    EXPECT_EQ(mapStemOfPath(value), value);
    EXPECT_NE(mapFilePath(value), value);
    EXPECT_EQ(mapStemOfPath(mapFilePath(value)), value);
}

// The server's match rules come from the named preset, with only deliberately
// set options on top -- the default config is the ctf preset, apart from the flag-scoring copies.
TEST(GameConfigTest, ModeRulesFromConfigApplyOverridesOverThePreset) {
    GameConfig config;
    ModeRules expected = rulesFor(ModeKind::k_ctf);
    expected.flag_kill_holder =
        static_cast<decltype(expected.flag_kill_holder)>(config.flag_kill_holder);
    expected.flag_kill_others =
        static_cast<decltype(expected.flag_kill_others)>(config.flag_kill_others);
    expected.flag_hold_score =
        static_cast<decltype(expected.flag_hold_score)>(config.flag_hold_score);
    EXPECT_EQ(modeRulesFromConfig(config), expected);

    config.game_mode = "tdm";
    config.team_count = 3;
    config.score_limit = 7;
    config.friendly_fire = true;
    ModeRules const tdm = modeRulesFromConfig(config);
    EXPECT_EQ(tdm.kind, ModeKind::k_tdm);
    EXPECT_EQ(tdm.team_count, 3);
    EXPECT_EQ(tdm.score_limit, 7u);
    EXPECT_TRUE(tdm.friendly_fire);
    EXPECT_EQ(tdm.time_limit_s, rulesFor(ModeKind::k_tdm).time_limit_s);  // untouched by config
}

// suit_cap_<suit>: -1 keeps the preset, 0..3 set that suit's thirds (0 closes it).
TEST(GameConfigTest, SuitCapKeysOverrideOneSuitEachAndMinusOneKeepsThePreset) {
    std::array<int GameConfig::*, 3> const keys{
        &GameConfig::suit_cap_light, &GameConfig::suit_cap_medium, &GameConfig::suit_cap_heavy};
    ModeRules const preset = rulesFor(ModeKind::k_tdm);
    for (std::size_t i = 0; i < keys.size(); ++i) {
        for (int const v : {-1, 0, 3}) {
            GameConfig config;
            config.game_mode = "tdm";
            config.*keys[i] = v;
            ModeRules const rules = modeRulesFromConfig(config);
            for (std::size_t j = 0; j < keys.size(); ++j) {
                std::uint8_t const want =
                    (j == i && v >= 0) ? static_cast<std::uint8_t>(v) : preset.suit_cap_thirds[j];
                EXPECT_EQ(rules.suit_cap_thirds[j], want) << i << " " << v << " " << j;
            }
        }
    }
}

// The new mode name is one more EnumField choice like any other, and
// modeRulesFromConfig maps it to the new ModeKind -- every other known mode must keep parsing
// too, so adding the choice never drops one of its neighbours.
TEST(GameConfigTest, GameModeAcceptsSliceWarsAndEveryOtherKnownMode) {
    std::vector<std::string> const known_modes = {
        "roam", "duel", "shootout", "ffa", "tdm", "ctf", "control", "roughball", "slice_wars"};
    for (std::string const& mode : known_modes) {
        std::vector<std::string> warnings;
        GameConfig const config = parseGameConfig("game_mode = " + mode + "\n", &warnings);
        EXPECT_TRUE(warnings.empty()) << mode;
        EXPECT_EQ(config.game_mode, mode) << mode;
    }

    GameConfig config;
    config.game_mode = "slice_wars";
    EXPECT_EQ(modeRulesFromConfig(config).kind, ModeKind::k_slice_wars);
}

// -- flag_return_s ------------------------------------------------

TEST(GameConfigTest, FlagReturnSDefaultMatchesEveryModePreset) {
    for (ModeKind const kind : k_all_mode_kinds) {
        EXPECT_EQ(static_cast<long long>(rulesFor(kind).flag_return_s), GameConfig{}.flag_return_s)
            << modeName(kind);
    }
}

TEST(GameConfigTest, FlagReturnSSerializesInTheServerDomainOnly) {
    GameConfig custom;
    custom.flag_return_s = 45;

    std::string const server_text = serializeGameConfigDomain(ConfigSection::k_server, custom);
    EXPECT_NE(server_text.find("flag_return_s = 45"), std::string::npos) << server_text;
    DomainParseResult const server_round =
        parseGameConfigDomain(ConfigSection::k_server, server_text);
    EXPECT_TRUE(server_round.ok());
    EXPECT_TRUE(server_round.warnings.empty());
    EXPECT_EQ(server_round.config.flag_return_s, 45);

    for (ConfigSection const domain : allConfigSections()) {
        if (domain == ConfigSection::k_server) continue;
        std::string const text = serializeGameConfigDomain(domain, custom);
        EXPECT_EQ(text.find("flag_return_s"), std::string::npos)
            << configSectionName(domain) << ": " << text;
    }
}

// zero-means-preset: modeRulesFromConfig's own doc, the same idiom every other ModeRules
// override field follows.
TEST(GameConfigTest, ModeRulesFromConfigFlagReturnSZeroKeepsThePresetNonZeroOverrides) {
    GameConfig config;
    config.flag_return_s = 0;
    EXPECT_EQ(modeRulesFromConfig(config).flag_return_s, rulesFor(ModeKind::k_roam).flag_return_s);

    config.flag_return_s = 45;
    EXPECT_EQ(modeRulesFromConfig(config).flag_return_s, 45u);
}

// -- ctf_overtime_min ------------------------------------

TEST(GameConfigTest, CtfOvertimeMinDefaultMatchesTheCtfPreset) {
    EXPECT_EQ(GameConfig{}.ctf_overtime_min, rulesFor(ModeKind::k_ctf).overtime_min);
}

TEST(GameConfigTest, CtfOvertimeMinParsesMinusOneZeroAndMinutes) {
    std::vector<std::string> warnings;
    EXPECT_EQ(parseGameConfig("ctf_overtime_min = -1\n", &warnings).ctf_overtime_min, -1);
    EXPECT_EQ(parseGameConfig("ctf_overtime_min = 0\n", &warnings).ctf_overtime_min, 0);
    EXPECT_EQ(parseGameConfig("ctf_overtime_min = 3\n", &warnings).ctf_overtime_min, 3);
    EXPECT_TRUE(warnings.empty());
}

TEST(GameConfigTest, CtfOvertimeMinOutOfRangeWarnsAndKeepsTheDefault) {
    for (std::string const value : {"-2", "100000"}) {
        std::vector<std::string> warnings;
        GameConfig const config = parseGameConfig("ctf_overtime_min = " + value + "\n", &warnings);
        EXPECT_EQ(config.ctf_overtime_min, GameConfig{}.ctf_overtime_min) << value;
        ASSERT_EQ(warnings.size(), 1u) << value;
        EXPECT_NE(warnings[0].find("ctf_overtime_min"), std::string::npos);
    }
}

TEST(GameConfigTest, CtfOvertimeMinRoundTripsInTheServerDomainOnly) {
    for (int const minutes : {-1, 0, 7}) {
        GameConfig custom;
        custom.ctf_overtime_min = minutes;
        std::string const server_text = serializeGameConfigDomain(ConfigSection::k_server, custom);
        DomainParseResult const round = parseGameConfigDomain(ConfigSection::k_server, server_text);
        EXPECT_TRUE(round.ok());
        EXPECT_TRUE(round.warnings.empty());
        EXPECT_EQ(round.config.ctf_overtime_min, minutes) << server_text;
    }
    GameConfig custom;
    custom.ctf_overtime_min = 7;
    for (ConfigSection const domain : allConfigSections()) {
        if (domain == ConfigSection::k_server) continue;
        EXPECT_EQ(serializeGameConfigDomain(domain, custom).find("ctf_overtime_min"),
                  std::string::npos)
            << configSectionName(domain);
    }
}

TEST(GameConfigTest, ModeRulesFromConfigAppliesCtfOvertimeMinToCtfOnlyZeroIncluded) {
    GameConfig config;
    config.game_mode = "ctf";
    for (int const minutes : {-1, 0, 7}) {
        config.ctf_overtime_min = minutes;
        EXPECT_EQ(modeRulesFromConfig(config).overtime_min, minutes);
    }
    for (std::string const mode : {"tdm", "roughball", "duel"}) {
        config.game_mode = mode;
        for (int const minutes : {-1, 7}) {
            config.ctf_overtime_min = minutes;
            EXPECT_EQ(modeRulesFromConfig(config).overtime_min,
                      rulesFor(*modeKindFromName(mode)).overtime_min)
                << mode;
        }
    }
}

// -- match_limit / map_time_limit_s ----------------------

TEST(GameConfigTest, MatchLimitAndMapClockKeepThePresetAtZero) {
    GameConfig config;
    config.game_mode = "duel";
    config.match_limit = 0;
    config.map_time_limit_s = 0;
    ModeRules const rules = modeRulesFromConfig(config);
    EXPECT_EQ(rules.match_limit, rulesFor(ModeKind::k_duel).match_limit);
    EXPECT_EQ(rules.map_time_limit_s, rulesFor(ModeKind::k_duel).map_time_limit_s);
}

TEST(GameConfigTest, MatchLimitAndMapClockMinusOneTurnTheRuleOff) {
    GameConfig config;
    config.game_mode = "duel";
    config.match_limit = -1;
    config.map_time_limit_s = -1;
    ModeRules const rules = modeRulesFromConfig(config);
    EXPECT_EQ(rules.match_limit, 0u);
    EXPECT_EQ(rules.map_time_limit_s, 0u);
}

TEST(GameConfigTest, MatchLimitAndMapClockPositiveOverrideThePreset) {
    GameConfig config;
    config.game_mode = "duel";
    config.match_limit = 3;
    config.map_time_limit_s = 90;
    ModeRules const rules = modeRulesFromConfig(config);
    EXPECT_EQ(rules.match_limit, 3u);
    EXPECT_EQ(rules.map_time_limit_s, 90u);
    // Each key alone leaves the other at its preset.
    config.map_time_limit_s = 0;
    EXPECT_EQ(modeRulesFromConfig(config).map_time_limit_s,
              rulesFor(ModeKind::k_duel).map_time_limit_s);
}

// -- tutorial_completed ----------------------------------

// -- speed_unit --------------------------------------------

TEST(GameConfigTest, SpeedUnitParsesEveryDocumentedWord) {
    std::vector<std::string> warnings;
    EXPECT_EQ(parseGameConfig("speed_unit = kmh\n", &warnings).speed_unit, "kmh");
    EXPECT_EQ(parseGameConfig("speed_unit = ms\n", &warnings).speed_unit, "ms");
    EXPECT_EQ(parseGameConfig("speed_unit = mph\n", &warnings).speed_unit, "mph");
    EXPECT_TRUE(warnings.empty());
}

// A typo that isn't one of the three token words warns and keeps the "kmh" default -- the same
// soft-fail EnumField rule every other enum field follows.
TEST(GameConfigTest, SpeedUnitUnknownValueWarnsAndKeepsTheDefault) {
    std::vector<std::string> warnings;
    GameConfig const config = parseGameConfig("speed_unit = kph\n", &warnings);
    EXPECT_EQ(config.speed_unit, "kmh");
    ASSERT_EQ(warnings.size(), 1u);
    EXPECT_NE(warnings[0].find("speed_unit"), std::string::npos);
}

TEST(GameConfigTest, SpeedUnitSerializesInTheGameDomainOnly) {
    GameConfig custom;
    custom.speed_unit = "mph";

    std::string const game_text = serializeGameConfigDomain(ConfigSection::k_game, custom);
    EXPECT_NE(game_text.find("speed_unit = mph"), std::string::npos) << game_text;
    DomainParseResult const game_round = parseGameConfigDomain(ConfigSection::k_game, game_text);
    EXPECT_TRUE(game_round.ok());
    EXPECT_TRUE(game_round.warnings.empty());
    EXPECT_EQ(game_round.config.speed_unit, "mph");

    for (ConfigSection const domain : allConfigSections()) {
        if (domain == ConfigSection::k_game) continue;
        std::string const text = serializeGameConfigDomain(domain, custom);
        EXPECT_EQ(text.find("speed_unit"), std::string::npos)
            << configSectionName(domain) << ": " << text;
    }
}

// -- Crosshair file --------------------------------

// game_config.hpp cannot depend on `render` (see the same reasoning as
// SeededHudDefaultsMatchDefaultHudLinesLineForLine above), so defaultCrosshairFileText() is a
// separately-spelled-out copy of what render::defaultCrosshairLines() itself parses to. This is
// the one place both sides are checked against each other.
TEST(GameConfigTest, DefaultCrosshairFileTextParsesAndMatchesDefaultCrosshairLines) {
    render::CrosshairSet const set = render::parseCrosshairFile(defaultCrosshairFileText());
    EXPECT_TRUE(set.errors.empty());
    std::vector<std::string> const expected = render::defaultCrosshairLines();
    ASSERT_EQ(set.elements.size(), expected.size());
    for (std::size_t i = 0; i < expected.size(); ++i) {
        EXPECT_EQ(render::serializeHudElement(set.elements[i]), expected[i]) << "line " << i;
    }
    std::set<std::string> groups;
    for (render::HudElement const& e : set.elements) groups.insert(e.group);
    EXPECT_EQ(groups, (std::set<std::string>{"default", "kind:disc", "family:shuriken_launcher",
                                             "kind:bolt", "family:impaler", "kind:grenade",
                                             "kind:mortar", "weapon:railgun"}));
}

TEST(GameConfigTest, CrosshairFileNameAppendsTheDomainSuffix) {
    EXPECT_EQ(crosshairFileName("mine"), "mine.crosshair.cfg");
}

TEST(GameConfigTest, DiscoverCrosshairNamesMissingDirYieldsJustDefault) {
    std::string const dir = tempPath("crosshair_names_missing_dir");
    removeAllIfExists(dir);
    EXPECT_EQ(discoverCrosshairNames(dir), (std::vector<std::string>{"default"}));
}

TEST(GameConfigTest, DiscoverCrosshairNamesFindsOnlyGrammarValidCrosshairFiles) {
    std::string const dir = tempPath("crosshair_names_dir");
    removeAllIfExists(dir);
    std::filesystem::create_directories(dir);
    {
        std::ofstream(dir + "/a.crosshair.cfg", std::ios::trunc) << "# a\n";
    }
    {
        std::ofstream(dir + "/bad name.crosshair.cfg", std::ios::trunc) << "# bad\n";
    }
    {
        std::ofstream(dir + "/x.hud.cfg", std::ios::trunc) << "# not a crosshair file\n";
    }
    EXPECT_EQ(discoverCrosshairNames(dir), (std::vector<std::string>{"a", "default"}));
}

// -- loadGameConfigNamedSet ---------------

GameConfig namedSetCustomConfig() {
    GameConfig custom;
    custom.window_width = 1600;
    custom.player_name = "Ada";
    custom.player_color_r = 11;
    custom.player_uid = "0123456789abcdef";
    custom.net_port = 4321;
    custom.mouse_dpi = 1600;
    custom.bind_move_left = {"J", "H"};
    return custom;
}

void writeText(std::string const& path, std::string const& text) {
    std::ofstream out(path, std::ios::binary);
    out << text;
}

std::string freshNamedSetDir(char const* leaf) {
    std::string const dir = tempPath(leaf);
    removeAllIfExists(dir);
    std::filesystem::create_directories(dir);
    return dir;
}

void writeNamedSet(std::string const& dir, std::string const& name, GameConfig const& config) {
    for (ConfigSection const domain : allConfigSections()) {
        writeText(dir + "/" + domainFileName(name, domain),
                  serializeGameConfigDomain(domain, config));
    }
}

std::map<std::string, std::string> snapshotDir(std::string const& dir) {
    std::map<std::string, std::string> files;
    for (auto const& entry : std::filesystem::directory_iterator(dir)) {
        std::ifstream in(entry.path(), std::ios::binary);
        std::ostringstream text;
        text << in.rdbuf();
        files[entry.path().filename().string()] = text.str();
    }
    return files;
}

TEST(LoadGameConfigNamedSetTest, AllSixFilesPresentLoadsEveryFieldAsWritten) {
    std::string const dir = freshNamedSetDir("named_set_all");
    GameConfig const custom = namedSetCustomConfig();
    writeNamedSet(dir, "ada", custom);

    std::vector<std::string> warnings;
    GameConfig const loaded = loadGameConfigNamedSet(dir, "ada", &warnings);
    EXPECT_TRUE(warnings.empty()) << (warnings.empty() ? "" : warnings[0]);
    EXPECT_EQ(serializeGameConfig(loaded), serializeGameConfig(custom));
}

TEST(LoadGameConfigNamedSetTest, AMissingDomainFileYieldsSchemaDefaultsNotTheDefaultSet) {
    std::string const dir = freshNamedSetDir("named_set_missing");
    GameConfig const custom = namedSetCustomConfig();
    writeNamedSet(dir, "ada", custom);
    std::filesystem::remove(dir + "/" + domainFileName("ada", ConfigSection::k_graphics));
    // A default set with a different graphics value must not be used as the fallback.
    GameConfig default_set;
    default_set.window_width = 1920;
    writeNamedSet(dir, "default", default_set);

    GameConfig const loaded = loadGameConfigNamedSet(dir, "ada");
    GameConfig const schema;
    EXPECT_EQ(loaded.window_width, schema.window_width);
    EXPECT_EQ(loaded.player_name, "Ada");
    EXPECT_EQ(loaded.net_port, 4321);
    EXPECT_EQ(loaded.mouse_dpi, 1600);
}

TEST(LoadGameConfigNamedSetTest, ACrossDomainLineWarnsAndTheRestOfThatDomainApplies) {
    std::string const dir = freshNamedSetDir("named_set_malformed");
    GameConfig const custom = namedSetCustomConfig();
    writeNamedSet(dir, "ada", custom);
    writeText(dir + "/" + domainFileName("ada", ConfigSection::k_input),
              "window_width = 999\nmouse_dpi = 800\nkill_cam = false\nbind_jump = F9, \n");

    std::vector<std::string> warnings;
    GameConfig const loaded = loadGameConfigNamedSet(dir, "ada", &warnings);
    // One warning per foreign line (a graphics key and a game key), each naming its key.
    for (std::string const key : {"window_width", "kill_cam"}) {
        EXPECT_EQ(
            std::count_if(warnings.begin(), warnings.end(),
                          [&](std::string const& w) { return w.find(key) != std::string::npos; }),
            1)
            << key;
    }
    // The in-domain lines before and after the foreign ones still apply.
    EXPECT_EQ(loaded.mouse_dpi, 800);
    EXPECT_EQ(loaded.bind_jump.primary, "F9");
    // A foreign line sets nothing: its own domain keeps the value of its own file.
    EXPECT_EQ(loaded.window_width, custom.window_width);
    EXPECT_EQ(loaded.kill_cam, custom.kill_cam);
    EXPECT_EQ(loaded.player_name, "Ada");
}

TEST(LoadGameConfigNamedSetTest, AMissingGameSoundOrRecordingFileYieldsThatDomainsDefaults) {
    for (ConfigSection const domain :
         {ConfigSection::k_game, ConfigSection::k_sound, ConfigSection::k_recording}) {
        SCOPED_TRACE(configSectionName(domain));
        std::string const dir = freshNamedSetDir("named_set_missing_new_domain");
        GameConfig custom = namedSetCustomConfig();
        custom.kill_cam = !GameConfig{}.kill_cam;
        custom.master_volume_percent = GameConfig{}.master_volume_percent / 2;
        custom.replay_ring = !GameConfig{}.replay_ring;
        writeNamedSet(dir, "ada", custom);
        std::filesystem::remove(dir + "/" + domainFileName("ada", domain));

        std::vector<std::string> warnings;
        GameConfig const loaded = loadGameConfigNamedSet(dir, "ada", &warnings);
        EXPECT_FALSE(warnings.empty());
        for (ConfigSection const other : allConfigSections()) {
            GameConfig const want = other == domain ? GameConfig{} : custom;
            EXPECT_FALSE(domainDiffers(other, loaded, want)) << configSectionName(other);
        }
    }
}

TEST(EnsureNamedConfigFilesTest, ASetFromBeforeTheSplitGetsOnlyTheThreeNewDomains) {
    std::string const dir = freshNamedSetDir("ensure_named_old_six");
    GameConfig const custom = namedSetCustomConfig();
    std::vector<ConfigSection> const added = {ConfigSection::k_game, ConfigSection::k_sound,
                                              ConfigSection::k_recording};
    std::map<std::string, std::string> written;
    for (ConfigSection const domain : allConfigSections()) {
        if (std::find(added.begin(), added.end(), domain) != added.end()) continue;
        std::string const file = domainFileName("ada", domain);
        written[file] = serializeGameConfigDomain(domain, custom);
        writeText(dir + "/" + file, written[file]);
    }
    EXPECT_EQ(ensureNamedConfigFiles(dir, "ada"), 3);
    std::map<std::string, std::string> after = snapshotDir(dir);
    for (auto const& [file, text] : written) EXPECT_EQ(after[file], text) << file;
    for (ConfigSection const domain : added) {
        EXPECT_TRUE(after.contains(domainFileName("ada", domain))) << configSectionName(domain);
    }
    EXPECT_EQ(ensureNamedConfigFiles(dir, "ada"), 0);
}

TEST(LoadGameConfigNamedSetTest, AnUnknownKeyWarnsAndKeepsOnlyThatFieldsDefault) {
    std::string const dir = freshNamedSetDir("named_set_unknown_key");
    GameConfig const custom = namedSetCustomConfig();
    writeNamedSet(dir, "ada", custom);
    writeText(dir + "/" + domainFileName("ada", ConfigSection::k_input),
              serializeGameConfigDomain(ConfigSection::k_input, custom) + "mystery_knob = 42\n");

    std::vector<std::string> warnings;
    GameConfig const loaded = loadGameConfigNamedSet(dir, "ada", &warnings);
    EXPECT_FALSE(warnings.empty());
    EXPECT_EQ(loaded.mouse_dpi, 1600);
}

TEST(LoadGameConfigNamedSetTest, WritesNothingAndIgnoresActiveCfg) {
    std::string const dir = freshNamedSetDir("named_set_readonly");
    GameConfig custom = namedSetCustomConfig();
    custom.player_uid.clear();  // an empty uid must not be minted or persisted
    writeNamedSet(dir, "ada", custom);
    GameConfig other;
    other.player_name = "Other";
    writeNamedSet(dir, "other", other);
    ASSERT_TRUE(writeActiveSelectionForName(dir, "other"));
    std::map<std::string, std::string> const before = snapshotDir(dir);

    GameConfig const loaded = loadGameConfigNamedSet(dir, "ada");
    EXPECT_EQ(loaded.player_name, "Ada");
    EXPECT_TRUE(loaded.player_uid.empty());
    EXPECT_EQ(snapshotDir(dir), before);
}

// The game_mode EnumField's choices are modeName of the offered kinds and its unlisted tokens
// modeName of the hidden kinds, each in enum order.
TEST(GameConfigTest, GameModeChoicesAndUnlistedPartitionEveryModeNameInEnumOrder) {
    std::vector<std::string_view> offered;
    std::vector<std::string_view> hidden;
    for (ModeKind const kind : k_all_mode_kinds) {
        (isOfferedMode(kind) ? offered : hidden).push_back(modeName(kind));
    }
    bool found = false;
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.key != "game_mode") continue;
        found = true;
        EnumField const* const spec = std::get_if<EnumField>(&field.spec);
        ASSERT_NE(spec, nullptr);
        EXPECT_EQ(spec->choices, offered);
        EXPECT_EQ(spec->unlisted, hidden);
    }
    EXPECT_TRUE(found);
}

TEST(GameConfigTest, ConfigSchemaJsonOffersFfaAndNotArenaAsAGameMode) {
    std::string const object = schemaObjectFor(configSchemaJson(), "game_mode");
    ASSERT_FALSE(object.empty());
    EXPECT_NE(object.find("\"ffa\""), std::string::npos) << object;
    EXPECT_EQ(object.find("\"arena\""), std::string::npos) << object;
}

TEST(GameConfigTest, ServerDomainGameModeFfaParsesWithoutWarning) {
    DomainParseResult const server =
        parseGameConfigDomain(ConfigSection::k_server, "game_mode = ffa\n");
    EXPECT_TRUE(server.ok());
    EXPECT_TRUE(server.warnings.empty());
    EXPECT_EQ(server.config.game_mode, "ffa");
}

TEST(GameConfigTest, ServerDomainGameModeArenaWarnsAndKeepsTheDefault) {
    DomainParseResult const server =
        parseGameConfigDomain(ConfigSection::k_server, "game_mode = arena\n");
    EXPECT_FALSE(server.warnings.empty());
    EXPECT_EQ(server.config.game_mode, GameConfig{}.game_mode);
}

// Smoke: a server config text naming ffa starts a teamless, kill-scored match on the ffa preset.
TEST(GameConfigSmokeTest, ServerTextWithFfaYieldsTheTeamlessKillPreset) {
    DomainParseResult const server =
        parseGameConfigDomain(ConfigSection::k_server, "game_mode = ffa\n");
    ASSERT_TRUE(server.ok());
    ModeRules const rules = modeRulesFromConfig(server.config);
    EXPECT_EQ(rules, rulesFor(ModeKind::k_ffa));
    EXPECT_EQ(rules.kind, ModeKind::k_ffa);
    EXPECT_EQ(rules.team_count, 0);
    EXPECT_EQ(rules.scoring, ScoringKind::k_kills);
}

// -- Offered and unlisted game modes ---------------------------------------

// The quoted tokens of the `"<list>":[...]` array inside `object`, in order; empty if absent.
std::vector<std::string> schemaArrayTokens(std::string const& object, std::string const& list) {
    std::vector<std::string> tokens;
    std::size_t const open = object.find("\"" + list + "\":[");
    if (open == std::string::npos) return tokens;
    std::size_t const close = object.find(']', open);
    std::size_t pos = object.find('[', open) + 1;
    while (pos < close) {
        std::size_t const start = object.find('"', pos);
        if (start == std::string::npos || start > close) break;
        std::size_t const end = object.find('"', start + 1);
        tokens.emplace_back(object.substr(start + 1, end - start - 1));
        pos = end + 1;
    }
    return tokens;
}

std::vector<std::string> modeNamesWhere(bool offered) {
    std::vector<std::string> names;
    for (ModeKind const kind : k_all_mode_kinds) {
        if (isOfferedMode(kind) == offered) names.emplace_back(modeName(kind));
    }
    return names;
}

TEST(GameConfigTest, ServerDomainAcceptsAnOfferedGameModeWithoutWarning) {
    for (std::string const& name : modeNamesWhere(true)) {
        DomainParseResult const server =
            parseGameConfigDomain(ConfigSection::k_server, "game_mode = " + name + "\n");
        EXPECT_TRUE(server.ok()) << name;
        EXPECT_TRUE(server.warnings.empty()) << name;
        EXPECT_EQ(server.config.game_mode, name);
    }
}

TEST(GameConfigTest, ServerDomainAcceptsAnUnlistedGameModeWithoutWarning) {
    for (std::string const& name : modeNamesWhere(false)) {
        DomainParseResult const server =
            parseGameConfigDomain(ConfigSection::k_server, "game_mode = " + name + "\n");
        EXPECT_TRUE(server.ok()) << name;
        EXPECT_TRUE(server.warnings.empty()) << name;
        EXPECT_EQ(server.config.game_mode, name);
    }
}

TEST(GameConfigTest, ServerDomainRoughballYieldsTheRoughballPreset) {
    DomainParseResult const server =
        parseGameConfigDomain(ConfigSection::k_server, "game_mode = roughball\n");
    EXPECT_TRUE(server.warnings.empty());
    EXPECT_EQ(modeRulesFromConfig(server.config), rulesFor(ModeKind::k_roughball));
}

TEST(GameConfigTest, ServerDomainGameModeInNeitherListWarnsAndKeepsTheDefault) {
    DomainParseResult const server =
        parseGameConfigDomain(ConfigSection::k_server, "game_mode = rugby\n");
    EXPECT_FALSE(server.warnings.empty());
    EXPECT_EQ(server.config.game_mode, GameConfig{}.game_mode);
}

TEST(GameConfigTest, ServerDomainUnlistedGameModeWithOtherCaseIsRejected) {
    DomainParseResult const server =
        parseGameConfigDomain(ConfigSection::k_server, "game_mode = Control\n");
    EXPECT_FALSE(server.warnings.empty());
    EXPECT_EQ(server.config.game_mode, GameConfig{}.game_mode);
}

TEST(GameConfigTest, UnlistedGameModeSerializesBackToTheSameLine) {
    DomainParseResult const server =
        parseGameConfigDomain(ConfigSection::k_server, "game_mode = slice_wars\n");
    ASSERT_TRUE(server.warnings.empty());
    std::string const text = serializeGameConfigDomain(ConfigSection::k_server, server.config);
    EXPECT_NE(text.find("game_mode = slice_wars\n"), std::string::npos) << text;
    DomainParseResult const again = parseGameConfigDomain(ConfigSection::k_server, text);
    EXPECT_TRUE(again.warnings.empty());
    EXPECT_EQ(again.config.game_mode, "slice_wars");
}

TEST(GameConfigTest, ConfigSchemaJsonGameModeListsOfferedAsChoicesAndHiddenAsUnlisted) {
    std::string const object = schemaObjectFor(configSchemaJson(), "game_mode");
    ASSERT_FALSE(object.empty());
    EXPECT_EQ(schemaArrayTokens(object, "choices"), modeNamesWhere(true)) << object;
    EXPECT_EQ(schemaArrayTokens(object, "unlisted"), modeNamesWhere(false)) << object;
    EXPECT_LT(object.find("\"choices\":["), object.find("\"unlisted\":[")) << object;
}

TEST(GameConfigTest, ConfigSchemaJsonGameModeListsPartitionEveryModeName) {
    std::string const object = schemaObjectFor(configSchemaJson(), "game_mode");
    std::vector<std::string> const choices = schemaArrayTokens(object, "choices");
    std::vector<std::string> const unlisted = schemaArrayTokens(object, "unlisted");
    std::set<std::string> const choice_set(choices.begin(), choices.end());
    std::set<std::string> all(choices.begin(), choices.end());
    for (std::string const& name : unlisted) {
        EXPECT_EQ(choice_set.count(name), 0U) << name << " is in both lists";
        all.insert(name);
    }
    std::set<std::string> expected;
    for (ModeKind const kind : k_all_mode_kinds) expected.emplace(modeName(kind));
    EXPECT_EQ(all, expected);
    EXPECT_EQ(choices.size() + unlisted.size(), expected.size());
}

TEST(GameConfigTest, ConfigSchemaJsonLeavesUnlistedOutOfAnEnumFieldWithoutUnlistedTokens) {
    std::string const object = schemaObjectFor(configSchemaJson(), "server_clamp");
    ASSERT_FALSE(object.empty());
    EXPECT_NE(object.find("\"choices\":["), std::string::npos) << object;
    EXPECT_EQ(object.find("\"unlisted\""), std::string::npos) << object;
}

TEST(GameConfigTest, ConfigSchemaJsonCarriesUnlistedOnlyOnFieldsWithUnlistedTokens) {
    std::string const schema = configSchemaJson();
    std::size_t marks = 0;
    for (std::size_t pos = schema.find("\"unlisted\""); pos != std::string::npos;
         pos = schema.find("\"unlisted\"", pos + 1)) {
        ++marks;
    }
    std::size_t with_unlisted = 0;
    for (FieldDescriptor const& field : fieldDescriptors()) {
        EnumField const* const spec = std::get_if<EnumField>(&field.spec);
        if (spec == nullptr || spec->unlisted.empty()) continue;
        ++with_unlisted;
        EXPECT_NE(schemaObjectFor(schema, std::string(field.key)).find("\"unlisted\":["),
                  std::string::npos)
            << field.key;
    }
    EXPECT_EQ(marks, with_unlisted);
    EXPECT_EQ(with_unlisted, 1U) << "only game_mode carries unlisted tokens";
}

// Smoke: a hand-written server config naming a hidden mode still starts it, while the schema
// both editors read lists that mode as unlisted, not as a choice.
TEST(GameConfigSmokeTest, ServerTextWithControlStartsControlButTheSchemaDoesNotOfferIt) {
    DomainParseResult const server = parseGameConfigDomain(
        ConfigSection::k_server,
        serializeGameConfigDomain(ConfigSection::k_server, GameConfig{}) + "game_mode = control\n");
    ASSERT_TRUE(server.ok());
    EXPECT_TRUE(server.warnings.empty());
    EXPECT_EQ(modeRulesFromConfig(server.config).kind, ModeKind::k_control);
    std::string const object = schemaObjectFor(configSchemaJson(), "game_mode");
    std::vector<std::string> const choices = schemaArrayTokens(object, "choices");
    std::vector<std::string> const unlisted = schemaArrayTokens(object, "unlisted");
    EXPECT_EQ(std::count(choices.begin(), choices.end(), "control"), 0) << object;
    EXPECT_EQ(std::count(unlisted.begin(), unlisted.end(), "control"), 1) << object;
}

TEST(GameConfigTest, ModeRulesFromConfigWithEachNameGivesThatPreset) {
    for (ModeKind const kind : k_all_mode_kinds) {
        GameConfig config;
        config.game_mode = std::string(modeName(kind));
        ModeRules const got = modeRulesFromConfig(config);
        ModeRules const want = rulesFor(kind);
        SCOPED_TRACE(modeName(kind));
        EXPECT_EQ(got.kind, want.kind);
        EXPECT_EQ(got.team_count, want.team_count);
        EXPECT_EQ(got.scoring, want.scoring);
        EXPECT_EQ(got.life, want.life);
        EXPECT_EQ(got.score_limit, want.score_limit);
        EXPECT_EQ(got.time_limit_s, want.time_limit_s);
        EXPECT_EQ(got.warmup_s, want.warmup_s);
        EXPECT_EQ(got.intermission_s, want.intermission_s);
        EXPECT_EQ(got.friendly_fire, want.friendly_fire);
    }
}

// -- Third-person port keys and direct view bindings ----------------------

TEST(GameConfigTest, ThirdPersonPortKeysRoundTripThroughTheGameDomain) {
    GameConfig custom;
    custom.third_1_enabled = false;
    custom.third_1_distance_m = GameConfig{}.third_1_distance_m + 0.5;
    custom.third_2_height_m = GameConfig{}.third_2_height_m + 0.25;
    custom.third_2_enabled = false;
    custom.third_3_side_m = GameConfig{}.third_3_side_m - 0.5;
    custom.third_3_distance_m = GameConfig{}.third_3_distance_m + 0.75;
    std::string const text = serializeGameConfigDomain(ConfigSection::k_game, custom);
    for (int port = 1; port <= 3; ++port) {
        for (std::string const suffix : {"enabled", "distance_m", "height_m", "side_m"}) {
            std::string const key = "third_" + std::to_string(port) + "_" + suffix;
            EXPECT_NE(text.find(key + " ="), std::string::npos) << key;
        }
    }
    DomainParseResult const result = parseGameConfigDomain(ConfigSection::k_game, text);
    ASSERT_TRUE(result.ok());
    EXPECT_TRUE(result.warnings.empty());
    EXPECT_FALSE(result.config.third_1_enabled);
    EXPECT_FALSE(result.config.third_2_enabled);
    EXPECT_EQ(result.config.third_3_enabled, custom.third_3_enabled);
    EXPECT_DOUBLE_EQ(result.config.third_1_distance_m, custom.third_1_distance_m);
    EXPECT_DOUBLE_EQ(result.config.third_2_height_m, custom.third_2_height_m);
    EXPECT_DOUBLE_EQ(result.config.third_3_side_m, custom.third_3_side_m);
    EXPECT_DOUBLE_EQ(result.config.third_3_distance_m, custom.third_3_distance_m);
}

// Every double port key rejects a value past its own descriptor's range, warns naming the key,
// and keeps the default -- the same rule as every DoubleField.
TEST(GameConfigTest, ThirdPersonPortDoublesOutOfRangeWarnAndKeepTheDefault) {
    int checked = 0;
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.key.rfind("third_", 0) != 0) continue;
        auto const* spec = std::get_if<DoubleField>(&field.spec);
        if (spec == nullptr) continue;
        EXPECT_EQ(field.section, ConfigSection::k_game) << field.key;
        for (double const bad : {spec->max + 1.0, spec->min - 1.0}) {
            std::vector<std::string> warnings;
            GameConfig const c = parseGameConfig(
                std::string(field.key) + " = " + std::to_string(bad) + "\n", &warnings);
            EXPECT_DOUBLE_EQ(c.*(spec->member), GameConfig{}.*(spec->member)) << field.key;
            ASSERT_EQ(warnings.size(), 1u) << field.key << " = " << bad;
            EXPECT_NE(warnings[0].find(field.key), std::string::npos);
        }
        ++checked;
    }
    EXPECT_EQ(checked, 9);
}

TEST(GameConfigTest, DirectViewBindingsDefaultUnboundAndRoundTripThroughTheInputDomain) {
    GameConfig const defaults{};
    EXPECT_TRUE(defaults.bind_view_first.primary.empty());
    EXPECT_TRUE(defaults.bind_view_third_1.primary.empty());
    EXPECT_TRUE(defaults.bind_view_third_2.primary.empty());
    EXPECT_TRUE(defaults.bind_view_third_3.primary.empty());

    GameConfig custom;
    custom.bind_view_first.primary = "F5";
    custom.bind_view_third_1.primary = "F6";
    custom.bind_view_third_2.primary = "F7";
    custom.bind_view_third_2.secondary = "Keypad 2";
    custom.bind_view_third_3.primary = "F8";
    DomainParseResult const result = parseGameConfigDomain(
        ConfigSection::k_input, serializeGameConfigDomain(ConfigSection::k_input, custom));
    ASSERT_TRUE(result.ok());
    EXPECT_TRUE(result.warnings.empty());
    EXPECT_EQ(result.config.bind_view_first.primary, "F5");
    EXPECT_EQ(result.config.bind_view_third_1.primary, "F6");
    EXPECT_EQ(result.config.bind_view_third_2.primary, "F7");
    EXPECT_EQ(result.config.bind_view_third_2.secondary, "Keypad 2");
    EXPECT_EQ(result.config.bind_view_third_3.primary, "F8");
}

// -- The default guard -----------------------------------------------------------------

TEST(ProtectedConfigNameTest, OnlyTheExactWordDefaultIsProtected) {
    EXPECT_TRUE(isProtectedConfigName(k_protected_config_name));
    EXPECT_TRUE(isProtectedConfigName("default"));
    EXPECT_FALSE(isProtectedConfigName("Default"));
    EXPECT_FALSE(isProtectedConfigName("default2"));
    EXPECT_FALSE(isProtectedConfigName(""));
    EXPECT_FALSE(isProtectedConfigName("myset"));
}

TEST(ReadOnlyConfigFileTest, EveryDefaultFileAndOnlyTheTutorialLoadoutsAreReadOnly) {
    for (ConfigSection const domain : allConfigSections()) {
        EXPECT_TRUE(isReadOnlyConfigFile(k_protected_config_name, domain))
            << configSectionName(domain);
        EXPECT_EQ(isReadOnlyConfigFile(k_tutorial_loadouts_name, domain),
                  domain == ConfigSection::k_loadouts)
            << configSectionName(domain);
        EXPECT_FALSE(isReadOnlyConfigFile("myset", domain)) << configSectionName(domain);
        EXPECT_FALSE(isReadOnlyConfigFile("Tutorial", domain)) << configSectionName(domain);
    }
}

TEST(DomainDiffersTest, EqualConfigsDifferInNoDomain) {
    GameConfig const a;
    GameConfig const b;
    for (ConfigSection const domain : allConfigSections()) {
        EXPECT_FALSE(domainDiffers(domain, a, b)) << configSectionName(domain);
    }
}

TEST(DomainDiffersTest, AChangedFieldDiffersOnlyInItsOwnDomain) {
    GameConfig const a;
    GameConfig b;
    b.window_width = a.window_width + 64;
    for (ConfigSection const domain : allConfigSections()) {
        EXPECT_EQ(domainDiffers(domain, a, b), domain == ConfigSection::k_graphics)
            << configSectionName(domain);
    }
}

TEST(DomainDiffersTest, CommentsAndSpacingOfTheSourceTextNeverCount) {
    GameConfig base;
    base.window_width = 1600;
    std::string const plain = serializeGameConfigDomain(ConfigSection::k_graphics, base);
    std::string const noisy = "# a hand-written comment\n\n" + plain + "\n# trailing comment\n";
    DomainParseResult const parsed = parseGameConfigDomain(ConfigSection::k_graphics, noisy);
    ASSERT_TRUE(parsed.ok());
    EXPECT_EQ(parsed.config.window_width, 1600);
    EXPECT_FALSE(domainDiffers(ConfigSection::k_graphics, parsed.config, base));
}

TEST(DomainDiffersTest, OddSpacingAroundTheEqualsSignNeverCounts) {
    GameConfig base;
    base.window_width = 1600;
    std::string const plain = serializeGameConfigDomain(ConfigSection::k_graphics, base);
    std::string spaced;
    std::size_t line_start = 0;
    bool tight = true;
    while (line_start < plain.size()) {
        std::size_t line_end = plain.find('\n', line_start);
        if (line_end == std::string::npos) line_end = plain.size();
        std::string line = plain.substr(line_start, line_end - line_start);
        std::size_t const eq = line.find('=');
        if (eq != std::string::npos && !line.starts_with('#')) {
            std::size_t key_end = eq;
            while (key_end > 0 && line[key_end - 1] == ' ') --key_end;
            std::size_t value_start = eq + 1;
            while (value_start < line.size() && line[value_start] == ' ') ++value_start;
            std::string const key = line.substr(0, key_end);
            std::string const value = line.substr(value_start);
            line = tight ? key + "=" + value : "  " + key + "\t =    " + value + "   ";
            tight = !tight;
        }
        spaced += line + "\n";
        line_start = line_end + 1;
    }
    ASSERT_NE(spaced, plain);
    DomainParseResult const parsed = parseGameConfigDomain(ConfigSection::k_graphics, spaced);
    ASSERT_TRUE(parsed.ok());
    EXPECT_EQ(parsed.config.window_width, 1600);
    EXPECT_FALSE(domainDiffers(ConfigSection::k_graphics, parsed.config, base));
}

TEST(EnsureNamedConfigFilesTest, WritesEveryDomainWhenNoneExistAndDiscoveryListsTheName) {
    std::string const dir = freshNamedSetDir("ensure_named_every_domain");
    EXPECT_EQ(ensureNamedConfigFiles(dir, "foo"), static_cast<int>(allConfigSections().size()));
    for (ConfigSection const domain : allConfigSections()) {
        EXPECT_TRUE(std::filesystem::exists(dir + "/" + domainFileName("foo", domain)))
            << configSectionName(domain);
        std::vector<std::string> const names = discoverConfigNames(dir, domain);
        EXPECT_NE(std::find(names.begin(), names.end(), "foo"), names.end())
            << configSectionName(domain);
    }
}

TEST(EnsureNamedConfigFilesTest, CreatesAMissingDirectory) {
    std::string const dir = tempPath("ensure_named_missing_dir");
    removeAllIfExists(dir);
    EXPECT_EQ(ensureNamedConfigFiles(dir, "foo"), static_cast<int>(allConfigSections().size()));
    EXPECT_TRUE(std::filesystem::exists(dir + "/" + domainFileName("foo", ConfigSection::k_hud)));
}

TEST(EnsureNamedConfigFilesTest, CopiesDefaultsContentForEveryDomainButTheUid) {
    std::string const dir = freshNamedSetDir("ensure_named_copies_default");
    GameConfig custom;
    custom.window_width = 1600;
    custom.player_name = "Default Holder";
    writeNamedSet(dir, "default", custom);
    ASSERT_EQ(ensureNamedConfigFiles(dir, "foo"), static_cast<int>(allConfigSections().size()));
    GameConfig const foo = loadGameConfigNamedSet(dir, "foo");
    GameConfig const def = loadGameConfigNamedSet(dir, "default");
    for (ConfigSection const domain : allConfigSections()) {
        if (domain == ConfigSection::k_player) continue;
        EXPECT_FALSE(domainDiffers(domain, foo, def)) << configSectionName(domain);
    }
    EXPECT_EQ(foo.window_width, 1600);
    EXPECT_EQ(foo.player_name, "Default Holder");
}

TEST(EnsureNamedConfigFilesTest, LeavesAnExistingFileUntouchedAndWritesTheOthers) {
    std::string const dir = freshNamedSetDir("ensure_named_one_exists");
    std::string const hud_path = dir + "/" + domainFileName("foo", ConfigSection::k_hud);
    std::string const custom_text = "# hand-made\nhud_element_4 = type=fps anchor=top-left\n";
    writeText(hud_path, custom_text);
    EXPECT_EQ(ensureNamedConfigFiles(dir, "foo"), static_cast<int>(allConfigSections().size()) - 1);
    EXPECT_EQ(snapshotDir(dir)[domainFileName("foo", ConfigSection::k_hud)], custom_text);
    for (ConfigSection const domain : allConfigSections()) {
        EXPECT_TRUE(std::filesystem::exists(dir + "/" + domainFileName("foo", domain)))
            << configSectionName(domain);
    }
}

TEST(EnsureNamedConfigFilesTest, ASecondCallWritesNothing) {
    std::string const dir = freshNamedSetDir("ensure_named_twice");
    ASSERT_EQ(ensureNamedConfigFiles(dir, "foo"), static_cast<int>(allConfigSections().size()));
    auto const before = snapshotDir(dir);
    EXPECT_EQ(ensureNamedConfigFiles(dir, "foo"), 0);
    EXPECT_EQ(snapshotDir(dir), before);
}

TEST(EnsureNamedConfigFilesTest, ProtectedOrInvalidNameWritesNothing) {
    std::string const dir = freshNamedSetDir("ensure_named_rejects");
    EXPECT_EQ(ensureNamedConfigFiles(dir, "default"), 0);
    EXPECT_EQ(ensureNamedConfigFiles(dir, "Bad Name!"), 0);
    EXPECT_EQ(ensureNamedConfigFiles(dir, ""), 0);
    EXPECT_TRUE(snapshotDir(dir).empty());
}

TEST(EnsureNamedConfigFilesTest, NeverWritesTheTutorialLoadouts) {
    std::string const dir = freshNamedSetDir("ensure_named_tutorial");
    std::string const name(k_tutorial_loadouts_name);
    EXPECT_EQ(ensureNamedConfigFiles(dir, name), static_cast<int>(allConfigSections().size()) - 1);
    EXPECT_FALSE(
        std::filesystem::exists(dir + "/" + domainFileName(name, ConfigSection::k_loadouts)));
}

TEST(EnsureNamedConfigFilesTest, PlayerFileGetsItsOwnFreshUid) {
    std::string const dir = freshNamedSetDir("ensure_named_fresh_uid");
    GameConfig custom;
    custom.player_uid = generatePlayerUid();
    ASSERT_FALSE(custom.player_uid.empty());
    writeNamedSet(dir, "default", custom);
    ASSERT_EQ(ensureNamedConfigFiles(dir, "foo"), static_cast<int>(allConfigSections().size()));
    GameConfig const foo = loadGameConfigNamedSet(dir, "foo");
    EXPECT_FALSE(foo.player_uid.empty());
    EXPECT_NE(foo.player_uid, custom.player_uid);
}

// -- Colour scheme ---------------------------------

TEST(GameConfigTest, ColorSchemeAcceptsItsThreeWordsAndRejectsAnUnknownWord) {
    std::vector<std::string> warnings;
    for (std::string const word : {"default", "canonical", "override"}) {
        EXPECT_EQ(parseGameConfig("color_scheme = " + word + "\n", &warnings).color_scheme, word);
    }
    EXPECT_TRUE(warnings.empty());
    GameConfig const bad = parseGameConfig("color_scheme = canon\n", &warnings);
    EXPECT_EQ(bad.color_scheme, GameConfig{}.color_scheme);
    EXPECT_EQ(warnings.size(), 1u);
}

TEST(GameConfigTest, ColorOverridePercentOutsideZeroToHundredWarnsAndKeepsTheDefault) {
    for (std::string const bad : {"101", "-1"}) {
        std::vector<std::string> warnings;
        EXPECT_EQ(parseGameConfig("color_enemy_effect_percent = " + bad + "\n", &warnings)
                      .color_enemy_effect_percent,
                  GameConfig{}.color_enemy_effect_percent)
            << bad;
        EXPECT_EQ(warnings.size(), 1u) << bad;
    }
}

// Every IntField: its own bounds parse cleanly; one past either bound keeps the default and adds
// exactly one note.
TEST(GameConfigTest, AnIntFieldValueOutsideItsRangeKeepsTheDefaultWithOneNote) {
    GameConfig const defaults;
    std::size_t checked = 0;
    for (FieldDescriptor const& field : fieldDescriptors()) {
        IntField const* spec = std::get_if<IntField>(&field.spec);
        if (spec == nullptr) continue;
        std::string const key(field.key);
        for (int const edge : {spec->min, spec->max}) {
            std::vector<std::string> warnings;
            GameConfig const ok =
                parseGameConfig(key + " = " + std::to_string(edge) + "\n", &warnings);
            EXPECT_EQ(ok.*(spec->member), edge) << key;
            EXPECT_TRUE(warnings.empty()) << key << " = " << edge;
        }
        std::vector<long long> outside;
        if (spec->min > INT_MIN) outside.push_back(static_cast<long long>(spec->min) - 1);
        if (spec->max < INT_MAX) outside.push_back(static_cast<long long>(spec->max) + 1);
        for (long long const bad : outside) {
            std::vector<std::string> warnings;
            GameConfig const kept =
                parseGameConfig(key + " = " + std::to_string(bad) + "\n", &warnings);
            EXPECT_EQ(kept.*(spec->member), defaults.*(spec->member)) << key << " = " << bad;
            EXPECT_EQ(warnings.size(), 1u) << key << " = " << bad;
            ++checked;
        }
    }
    EXPECT_GT(checked, 0u);
}

TEST(GameConfigTest, BotsRangeEndsAtTheBotCap) {
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.key != "bots") continue;
        IntField const* spec = std::get_if<IntField>(&field.spec);
        ASSERT_NE(spec, nullptr);
        EXPECT_EQ(spec->max, static_cast<int>(k_max_bots));
        return;
    }
    FAIL() << "bots missing from the descriptor table";
}

TEST(GameConfigTest, EachOutOfRangeLineAddsItsOwnNote) {
    for (FieldDescriptor const& field : fieldDescriptors()) {
        IntField const* spec = std::get_if<IntField>(&field.spec);
        if (spec == nullptr || spec->max == INT_MAX) continue;
        std::string const line = std::string(field.key) + " = " +
                                 std::to_string(static_cast<long long>(spec->max) + 1) + "\n";
        std::vector<std::string> warnings;
        (void)parseGameConfig(line + line, &warnings);
        EXPECT_EQ(warnings.size(), 2u) << field.key;
        return;
    }
    GTEST_SKIP() << "no bounded IntField";
}

TEST(GameConfigTest, VsyncParsesBothTokens) {
    for (bool const value : {true, false}) {
        std::vector<std::string> warnings;
        GameConfig const config =
            parseGameConfig(std::string("vsync = ") + (value ? "true" : "false") + "\n", &warnings);
        EXPECT_EQ(config.vsync, value);
        EXPECT_TRUE(warnings.empty()) << value;
    }
}

TEST(GameConfigTest, VsyncRoundTripsThroughTheGraphicsDomain) {
    for (bool const value : {true, false}) {
        GameConfig custom;
        custom.vsync = value;
        DomainParseResult const result =
            parseGameConfigDomain(ConfigSection::k_graphics,
                                  serializeGameConfigDomain(ConfigSection::k_graphics, custom));
        EXPECT_TRUE(result.ok());
        EXPECT_EQ(result.config.vsync, value);
    }
}

TEST(GameConfigTest, MaxRenderFpsDescriptorRangeIsTheFrameCapBounds) {
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.key != "max_render_fps") continue;
        DoubleField const* spec = std::get_if<DoubleField>(&field.spec);
        ASSERT_NE(spec, nullptr);
        EXPECT_EQ(spec->min, k_min_render_fps);
        EXPECT_EQ(spec->max, k_max_render_fps);
        return;
    }
    FAIL() << "max_render_fps missing from the descriptor table";
}

TEST(GameConfigTest, MaxRenderFpsAcceptsBothBoundsAndRejectsAboveTheTop) {
    for (double const edge : {k_min_render_fps, k_max_render_fps}) {
        std::vector<std::string> warnings;
        GameConfig const config =
            parseGameConfig("max_render_fps = " + std::to_string(edge) + "\n", &warnings);
        EXPECT_EQ(config.max_render_fps, edge);
        EXPECT_TRUE(warnings.empty()) << edge;
    }
    std::vector<std::string> warnings;
    GameConfig const config = parseGameConfig(
        "max_render_fps = " + std::to_string(k_max_render_fps + 1.0) + "\n", &warnings);
    EXPECT_EQ(config.max_render_fps, GameConfig{}.max_render_fps);
    EXPECT_EQ(warnings.size(), 1u);
}

TEST(GameConfigTest, MaxRenderFpsNonFiniteKeepsTheDefaultWithOneNote) {
    for (std::string const bad : {"nan", "inf", "-inf"}) {
        std::vector<std::string> warnings;
        GameConfig const config = parseGameConfig("max_render_fps = " + bad + "\n", &warnings);
        EXPECT_EQ(config.max_render_fps, GameConfig{}.max_render_fps) << bad;
        EXPECT_EQ(warnings.size(), 1u) << bad;
    }
}

// ui_scale_percent is an integer in [k_min_ui_scale_percent, k_max_ui_scale_percent], default
// 100; out-of-range or non-integer values keep the default and warn.
TEST(GameConfigTest, UiScalePercentDefaultsTo100AndParsesBothBounds) {
    EXPECT_EQ(GameConfig{}.ui_scale_percent, 100);
    for (int const edge : {k_min_ui_scale_percent, k_max_ui_scale_percent}) {
        std::vector<std::string> warnings;
        EXPECT_EQ(parseGameConfig("ui_scale_percent = " + std::to_string(edge) + "\n", &warnings)
                      .ui_scale_percent,
                  edge);
        EXPECT_TRUE(warnings.empty()) << edge;
    }
}

TEST(GameConfigTest, UiScalePercentOutOfRangeOrNonIntegerWarnsAndKeepsTheDefault) {
    for (std::string const bad :
         {std::to_string(k_min_ui_scale_percent - 1), std::to_string(k_max_ui_scale_percent + 1),
          std::string("abc"), std::string("1.5")}) {
        std::vector<std::string> warnings;
        EXPECT_EQ(parseGameConfig("ui_scale_percent = " + bad + "\n", &warnings).ui_scale_percent,
                  GameConfig{}.ui_scale_percent)
            << bad;
        EXPECT_EQ(warnings.size(), 1u) << bad;
    }
}

TEST(GameConfigTest, UiScalePercentRoundTripsThroughSerializeGameConfig) {
    for (int const value : {k_min_ui_scale_percent, 125, k_max_ui_scale_percent}) {
        GameConfig custom;
        custom.ui_scale_percent = value;
        std::vector<std::string> warnings;
        GameConfig const round = parseGameConfig(serializeGameConfig(custom), &warnings);
        EXPECT_TRUE(warnings.empty()) << (warnings.empty() ? "" : warnings.front());
        EXPECT_EQ(round.ui_scale_percent, value);
    }
}

TEST(GameConfigTest, UiScalePercentDescriptorIsAGraphicsIntWithTheDocumentedRange) {
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.key != "ui_scale_percent") continue;
        EXPECT_EQ(field.section, ConfigSection::k_graphics);
        EXPECT_FALSE(field.advanced);
        IntField const* spec = std::get_if<IntField>(&field.spec);
        ASSERT_NE(spec, nullptr);
        EXPECT_EQ(spec->min, k_min_ui_scale_percent);
        EXPECT_EQ(spec->max, k_max_ui_scale_percent);
        return;
    }
    FAIL() << "ui_scale_percent missing from the descriptor table";
}

// -- flag_kill_holder / flag_kill_others / flag_hold_score -----------

struct FlagScoreKey {
    char const* key;
    int GameConfig::* member;
};

std::array<FlagScoreKey, 3> const k_flag_score_keys{{
    {"flag_kill_holder", &GameConfig::flag_kill_holder},
    {"flag_kill_others", &GameConfig::flag_kill_others},
    {"flag_hold_score", &GameConfig::flag_hold_score},
}};

DomainParseResult parseServerLine(std::string const& key, std::string const& value) {
    return parseGameConfigDomain(ConfigSection::k_server, key + " = " + value + "\n");
}

TEST(FlagScoreConfigTest, AnAbsentKeyReadsAsItsDefault) {
    DomainParseResult const parsed = parseGameConfigDomain(ConfigSection::k_server, "bots = 0\n");
    ASSERT_TRUE(parsed.ok());
    EXPECT_TRUE(parsed.warnings.empty());
    for (FlagScoreKey const& k : k_flag_score_keys) {
        EXPECT_EQ(parsed.config.*k.member, GameConfig{}.*k.member) << k.key;
    }
}

TEST(FlagScoreConfigTest, TheDefaultsGiveEveryPresetItsOwnFlagScoreValues) {
    for (ModeKind const kind : k_all_mode_kinds) {
        GameConfig config;
        config.game_mode = std::string(modeName(kind));
        ModeRules const rules = modeRulesFromConfig(config);
        EXPECT_EQ(rules.flag_kill_holder, rulesFor(kind).flag_kill_holder) << modeName(kind);
        EXPECT_EQ(rules.flag_kill_others, rulesFor(kind).flag_kill_others) << modeName(kind);
        EXPECT_EQ(rules.flag_hold_score, rulesFor(kind).flag_hold_score) << modeName(kind);
    }
}

TEST(FlagScoreConfigTest, EachKeyAcceptsTheBoundsAndAValueInside) {
    for (FlagScoreKey const& k : k_flag_score_keys) {
        for (int const value : {0, 37, 1000}) {
            DomainParseResult const parsed = parseServerLine(k.key, std::to_string(value));
            EXPECT_TRUE(parsed.ok()) << k.key << " " << value;
            EXPECT_TRUE(parsed.warnings.empty()) << k.key << " " << value;
            EXPECT_EQ(parsed.config.*k.member, value) << k.key;
        }
    }
}

TEST(FlagScoreConfigTest, EachKeyJustOutsideTheRangeWarnsAndKeepsTheDefault) {
    for (FlagScoreKey const& k : k_flag_score_keys) {
        for (std::string const value : {"-1", "1001"}) {
            DomainParseResult const parsed = parseServerLine(k.key, value);
            EXPECT_EQ(parsed.config.*k.member, GameConfig{}.*k.member) << k.key << " " << value;
            ASSERT_EQ(parsed.warnings.size(), 1u) << k.key << " " << value;
            EXPECT_NE(parsed.warnings[0].find(k.key), std::string::npos) << parsed.warnings[0];
        }
    }
}

TEST(FlagScoreConfigTest, EachKeyWithANonNumberWarnsAndKeepsTheDefault) {
    for (FlagScoreKey const& k : k_flag_score_keys) {
        DomainParseResult const parsed = parseServerLine(k.key, "lots");
        EXPECT_EQ(parsed.config.*k.member, GameConfig{}.*k.member) << k.key;
        ASSERT_EQ(parsed.warnings.size(), 1u) << k.key;
        EXPECT_NE(parsed.warnings[0].find(k.key), std::string::npos) << parsed.warnings[0];
    }
}

TEST(FlagScoreConfigTest, ServerDomainSerializeThenParseIsAFixedPoint) {
    GameConfig custom;
    custom.flag_kill_holder = 10;
    custom.flag_kill_others = 0;
    custom.flag_hold_score = 1000;
    std::string const text = serializeGameConfigDomain(ConfigSection::k_server, custom);
    DomainParseResult const round = parseGameConfigDomain(ConfigSection::k_server, text);
    ASSERT_TRUE(round.ok());
    EXPECT_TRUE(round.warnings.empty());
    for (FlagScoreKey const& k : k_flag_score_keys) {
        EXPECT_EQ(round.config.*k.member, custom.*k.member) << k.key;
    }
    EXPECT_EQ(serializeGameConfigDomain(ConfigSection::k_server, round.config), text);
}

TEST(FlagScoreConfigTest, TheKeysAreAdvancedServerIntFieldsRangedZeroToAThousand) {
    for (FlagScoreKey const& k : k_flag_score_keys) {
        auto const it =
            std::find_if(fieldDescriptors().begin(), fieldDescriptors().end(),
                         [&](FieldDescriptor const& field) { return field.key == k.key; });
        ASSERT_NE(it, fieldDescriptors().end()) << k.key;
        EXPECT_EQ(it->section, ConfigSection::k_server) << k.key;
        EXPECT_FALSE(it->hidden) << k.key;
        EXPECT_TRUE(it->advanced) << k.key;
        IntField const* field = std::get_if<IntField>(&it->spec);
        ASSERT_NE(field, nullptr) << k.key;
        EXPECT_EQ(field->member, k.member) << k.key;
        EXPECT_EQ(field->min, 0) << k.key;
        EXPECT_EQ(field->max, 1000) << k.key;
    }
}

TEST(FlagScoreConfigTest, ModeRulesFromConfigCopiesTheThreeForEveryMode) {
    for (ModeKind const kind : k_all_mode_kinds) {
        GameConfig config;
        config.game_mode = std::string(modeName(kind));
        config.flag_kill_holder = 10;
        config.flag_kill_others = 3;
        config.flag_hold_score = 2;
        ModeRules const rules = modeRulesFromConfig(config);
        EXPECT_EQ(rules.flag_kill_holder, 10u) << modeName(kind);
        EXPECT_EQ(rules.flag_kill_others, 3u) << modeName(kind);
        EXPECT_EQ(rules.flag_hold_score, 2u) << modeName(kind);
    }
}

TEST(FlagScoreConfigTest, ModeRulesFromConfigCopiesZeroAsZeroNotAsKeepThePreset) {
    for (ModeKind const kind : k_all_mode_kinds) {
        GameConfig config;
        config.game_mode = std::string(modeName(kind));
        config.flag_kill_holder = 0;
        config.flag_kill_others = 0;
        config.flag_hold_score = 0;
        ModeRules const rules = modeRulesFromConfig(config);
        EXPECT_EQ(rules.flag_kill_holder, 0u) << modeName(kind);
        EXPECT_EQ(rules.flag_kill_others, 0u) << modeName(kind);
        EXPECT_EQ(rules.flag_hold_score, 0u) << modeName(kind);
    }
}

TEST(FlagScoreConfigTest, ModeRulesFromConfigLeavesEveryOtherRuleAlone) {
    for (ModeKind const kind : k_all_mode_kinds) {
        GameConfig plain;
        plain.game_mode = std::string(modeName(kind));
        plain.score_limit = 77;
        plain.friendly_fire = true;
        GameConfig flagged = plain;
        flagged.flag_kill_holder = 9;
        flagged.flag_kill_others = 0;
        flagged.flag_hold_score = 4;

        ModeRules got = modeRulesFromConfig(flagged);
        ModeRules const expected = modeRulesFromConfig(plain);
        got.flag_kill_holder = expected.flag_kill_holder;
        got.flag_kill_others = expected.flag_kill_others;
        got.flag_hold_score = expected.flag_hold_score;
        EXPECT_EQ(got, expected) << modeName(kind);
    }
}

std::optional<std::string> holdWarningFor(std::string const& mode, int hold) {
    GameConfig config;
    config.game_mode = mode;
    config.flag_hold_score = hold;
    return flagHoldScoreWarning(config);
}

TEST(FlagHoldScoreWarningTest, TdmWithAPositiveHoldScoreEarnsTheLine) {
    EXPECT_EQ(
        holdWarningFor("tdm", 1),
        std::optional<std::string>("flag_hold_score is ignored in tdm (it scores in ffa only)"));
}

TEST(FlagHoldScoreWarningTest, TdmWithoutAHoldScoreEarnsNone) {
    EXPECT_EQ(holdWarningFor("tdm", 0), std::nullopt);
}

TEST(FlagHoldScoreWarningTest, FfaWithAHoldScoreEarnsNone) {
    EXPECT_EQ(holdWarningFor("ffa", 1), std::nullopt);
}

TEST(FlagHoldScoreWarningTest, EveryOtherModeWithAHoldScoreEarnsNone) {
    for (ModeKind const kind : k_all_mode_kinds) {
        if (kind == ModeKind::k_tdm) continue;
        EXPECT_EQ(holdWarningFor(std::string(modeName(kind)), 1), std::nullopt) << modeName(kind);
    }
}

TEST(FlagHoldScoreWarningTest, AnUnknownModeStringEarnsNone) {
    EXPECT_EQ(holdWarningFor("teamdeathmatch", 1), std::nullopt);
}

TEST(FlagHoldScoreWarningTest, LoadGameConfigNamedSetPassesItOnOnceAndKeepsTheValue) {
    std::string const dir = freshNamedSetDir("named_set_flag_hold_tdm");
    GameConfig custom;
    custom.game_mode = "tdm";
    custom.flag_hold_score = 3;
    writeNamedSet(dir, "holdy", custom);

    std::vector<std::string> warnings;
    GameConfig const loaded = loadGameConfigNamedSet(dir, "holdy", &warnings);
    std::string const line = *flagHoldScoreWarning(custom);
    EXPECT_EQ(std::count(warnings.begin(), warnings.end(), line), 1);
    EXPECT_EQ(loaded.flag_hold_score, 3);
    EXPECT_EQ(loaded.game_mode, "tdm");
}

TEST(FlagHoldScoreWarningTest, LoadGameConfigNamedSetAddsNothingForAnFfaHoldScore) {
    std::string const dir = freshNamedSetDir("named_set_flag_hold_ffa");
    GameConfig custom;
    custom.game_mode = "ffa";
    custom.flag_hold_score = 3;
    writeNamedSet(dir, "holdy", custom);

    std::vector<std::string> warnings;
    GameConfig const loaded = loadGameConfigNamedSet(dir, "holdy", &warnings);
    EXPECT_TRUE(warnings.empty()) << (warnings.empty() ? "" : warnings[0]);
    EXPECT_EQ(loaded.flag_hold_score, 3);
}

// -- The six keys that are bool fields (game_config_fields.hpp's BoolField) --------

struct BoolKey {
    char const* key;
    bool GameConfig::* member;
};

constexpr std::array<BoolKey, 6> k_bool_keys = {{
    {"upnp", &GameConfig::upnp},
    {"friendly_fire", &GameConfig::friendly_fire},
    {"record_replays", &GameConfig::record_replays},
    {"tutorial_completed", &GameConfig::tutorial_completed},
    {"body_motion", &GameConfig::body_motion},
    {"death_debris", &GameConfig::death_debris},
}};

// The domain the descriptor table files `key` under, so the tests follow the table.
ConfigSection sectionOfKey(std::string_view key) {
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.key == key) return field.section;
    }
    ADD_FAILURE() << "no descriptor for " << key;
    return ConfigSection::k_game;
}

// The number of lines of `text` that start with `key =`.
std::size_t linesForKey(std::string const& text, std::string const& key) {
    std::size_t count = 0;
    std::istringstream stream(text);
    std::string line;
    while (std::getline(stream, line)) {
        if (line.starts_with(key + " =")) ++count;
    }
    return count;
}

class BoolKeyTest : public ::testing::TestWithParam<BoolKey> {};

TEST_P(BoolKeyTest, IsADescriptorBoolField) {
    bool found = false;
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.key != GetParam().key) continue;
        found = true;
        auto const* spec = std::get_if<BoolField>(&field.spec);
        ASSERT_NE(spec, nullptr) << GetParam().key;
        EXPECT_EQ(spec->member, GetParam().member) << GetParam().key;
    }
    EXPECT_TRUE(found) << GetParam().key;
}

TEST_P(BoolKeyTest, TrueAndFalseSetTheMemberWithoutAWarning) {
    BoolKey const k = GetParam();
    for (bool const value : {true, false}) {
        std::vector<std::string> warnings;
        std::string const text = std::string(k.key) + " = " + (value ? "true" : "false") + "\n";
        EXPECT_EQ(parseGameConfig(text, &warnings).*k.member, value) << text;
        EXPECT_TRUE(warnings.empty()) << text;

        DomainParseResult const domain = parseGameConfigDomain(sectionOfKey(k.key), text);
        EXPECT_TRUE(domain.ok()) << text;
        EXPECT_TRUE(domain.warnings.empty()) << text;
        EXPECT_EQ(domain.config.*k.member, value) << text;
    }
}

TEST_P(BoolKeyTest, AnAbsentKeyGivesTheDeclaredDefault) {
    BoolKey const k = GetParam();
    std::vector<std::string> warnings;
    EXPECT_EQ(parseGameConfig("", &warnings).*k.member, GameConfig{}.*k.member) << k.key;
    EXPECT_TRUE(warnings.empty());
}

TEST_P(BoolKeyTest, AnyOtherValueKeepsTheDefaultAndWarnsOnceNamingTheKey) {
    BoolKey const k = GetParam();
    for (char const* bad :
         {"1", "0", "on", "off", "True", "FALSE", "yes", "rigid", "garbage", ""}) {
        std::string const text = std::string(k.key) + " = " + bad + "\n";
        std::vector<std::string> warnings;
        EXPECT_EQ(parseGameConfig(text, &warnings).*k.member, GameConfig{}.*k.member) << text;
        ASSERT_EQ(warnings.size(), 1u) << text;
        EXPECT_NE(warnings[0].find(k.key), std::string::npos) << warnings[0];

        DomainParseResult const domain = parseGameConfigDomain(sectionOfKey(k.key), text);
        EXPECT_EQ(domain.config.*k.member, GameConfig{}.*k.member) << text;
        ASSERT_EQ(domain.warnings.size(), 1u) << text;
        EXPECT_NE(domain.warnings[0].find(k.key), std::string::npos) << domain.warnings[0];
    }
}

TEST_P(BoolKeyTest, SerializesOnceInItsOwnDomainAsTrueOrFalseAndRoundTrips) {
    BoolKey const k = GetParam();
    ConfigSection const own = sectionOfKey(k.key);
    for (bool const value : {true, false}) {
        GameConfig custom;
        custom.*k.member = value;
        std::string const text = serializeGameConfigDomain(own, custom);
        std::string const expected_line = std::string(k.key) + " = " + (value ? "true" : "false");
        EXPECT_EQ(linesForKey(text, k.key), 1u) << text;
        EXPECT_NE(text.find(expected_line + "\n"), std::string::npos) << expected_line;

        DomainParseResult const back = parseGameConfigDomain(own, text);
        EXPECT_TRUE(back.ok());
        EXPECT_TRUE(back.warnings.empty());
        EXPECT_EQ(back.config.*k.member, value) << k.key;
        EXPECT_EQ(serializeGameConfigDomain(own, back.config), text);

        for (ConfigSection const other : allConfigSections()) {
            if (other == own) continue;
            EXPECT_EQ(linesForKey(serializeGameConfigDomain(other, custom), k.key), 0u)
                << k.key << " in " << configSectionName(other);
        }
    }
}

TEST_P(BoolKeyTest, SchemaEntryIsABoolWithTheDefaultAndNoConstraints) {
    BoolKey const k = GetParam();
    std::string const object = schemaObjectFor(configSchemaJson(), k.key);
    ASSERT_FALSE(object.empty()) << k.key;
    EXPECT_NE(object.find("\"kind\":\"bool\""), std::string::npos) << object;
    std::string const want_default =
        std::string("\"default\":") + (GameConfig{}.*k.member ? "true" : "false");
    EXPECT_NE(object.find(want_default), std::string::npos) << object;
    EXPECT_EQ(object.find("\"min\""), std::string::npos) << object;
    EXPECT_EQ(object.find("\"max\""), std::string::npos) << object;
    EXPECT_EQ(object.find("\"choices\""), std::string::npos) << object;
}

INSTANTIATE_TEST_SUITE_P(SixKeys, BoolKeyTest, ::testing::ValuesIn(k_bool_keys),
                         [](::testing::TestParamInfo<BoolKey> const& info) {
                             return std::string(info.param.key);
                         });

// The defaults the header declares for the six keys.
TEST(GameConfigTest, TheSixBoolKeysDefaultAsDeclared) {
    GameConfig const d{};
    EXPECT_TRUE(d.upnp);
    EXPECT_FALSE(d.friendly_fire);
    EXPECT_TRUE(d.record_replays);
    EXPECT_FALSE(d.tutorial_completed);
    EXPECT_TRUE(d.body_motion);
    EXPECT_TRUE(d.death_debris);
}

TEST(GameConfigTest, FriendlyFireTrueTurnsItOnInEveryMode) {
    for (ModeKind const kind : k_all_mode_kinds) {
        GameConfig config;
        config.game_mode = std::string(modeName(kind));
        config.friendly_fire = true;
        EXPECT_TRUE(modeRulesFromConfig(config).friendly_fire) << modeName(kind);
    }
}

TEST(GameConfigTest, FriendlyFireFalseLeavesThePresetsValue) {
    for (ModeKind const kind : k_all_mode_kinds) {
        GameConfig config;
        config.game_mode = std::string(modeName(kind));
        config.friendly_fire = false;
        EXPECT_EQ(modeRulesFromConfig(config).friendly_fire, rulesFor(kind).friendly_fire)
            << modeName(kind);
    }
}

// -- Mode-dependent keys, help texts, server row order -----------------------

// The relation fieldAppliesToMode's Doxygen states for `key` under `kind`'s preset, computed
// from rulesFor and usesLadder; nullopt for a key the Doxygen puts under "every other key".
std::optional<bool> documentedAppliesToMode(std::string_view key, ModeKind kind) {
    ModeRules const preset = rulesFor(kind);
    if (key == "score_limit") return preset.scoring != ScoringKind::k_none;
    if (key == "match_limit" || key == "map_time_limit_s") {
        return usesLadder(preset.kind, preset.life);
    }
    if (key == "friendly_fire" || key == "bot_team") return preset.team_count > 0;
    if (key == "ctf_overtime_min") return kind == ModeKind::k_ctf;
    if (key == "flag_hold_score") {
        return preset.team_count == 0 && preset.scoring == ScoringKind::k_kills;
    }
    if (key == "flag_kill_holder" || key == "flag_kill_others") {
        return preset.scoring == ScoringKind::k_kills || preset.scoring == ScoringKind::k_lives;
    }
    return std::nullopt;
}

constexpr std::array<std::string_view, 9> k_mode_restricted_keys{
    "score_limit",      "match_limit",     "map_time_limit_s", "friendly_fire",    "bot_team",
    "ctf_overtime_min", "flag_hold_score", "flag_kill_holder", "flag_kill_others",
};

TEST(FieldAppliesToModeTest, EachRestrictedKeyFollowsItsDocumentedRuleInEveryMode) {
    for (std::string_view const key : k_mode_restricted_keys) {
        for (ModeKind const kind : k_all_mode_kinds) {
            std::optional<bool> const expected = documentedAppliesToMode(key, kind);
            ASSERT_TRUE(expected.has_value()) << key;
            EXPECT_EQ(fieldAppliesToMode(key, kind), *expected) << key << " " << modeName(kind);
        }
    }
}

TEST(FieldAppliesToModeTest, UnrestrictedServerKeysApplyToEveryMode) {
    for (std::string_view const key : {"time_limit_s", "warmup_s", "team_count"}) {
        for (ModeKind const kind : k_all_mode_kinds) {
            EXPECT_TRUE(fieldAppliesToMode(key, kind)) << key << " " << modeName(kind);
        }
    }
}

TEST(FieldAppliesToModeTest, EveryServerKeyOutsideTheRestrictedListAppliesToEveryMode) {
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.section != ConfigSection::k_server) continue;
        if (documentedAppliesToMode(field.key, ModeKind::k_roam).has_value()) continue;
        for (ModeKind const kind : k_all_mode_kinds) {
            EXPECT_TRUE(fieldAppliesToMode(field.key, kind)) << field.key << " " << modeName(kind);
        }
    }
}

TEST(FieldAppliesToModeTest, KeysOfOtherSectionsApplyToEveryMode) {
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.section == ConfigSection::k_server) continue;
        for (ModeKind const kind : k_all_mode_kinds) {
            EXPECT_TRUE(fieldAppliesToMode(field.key, kind)) << field.key << " " << modeName(kind);
        }
    }
}

TEST(FieldAppliesToModeTest, UnknownAndEmptyKeysApplyToEveryMode) {
    for (std::string_view const key : {"no_such_key", "", "score_limit_x", "SCORE_LIMIT"}) {
        for (ModeKind const kind : k_all_mode_kinds) {
            EXPECT_TRUE(fieldAppliesToMode(key, kind)) << "'" << key << "' " << modeName(kind);
        }
    }
}

std::vector<FieldDescriptor const*> serverRows() {
    std::vector<FieldDescriptor const*> rows;
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.section == ConfigSection::k_server) rows.push_back(&field);
    }
    return rows;
}

TEST(GameConfigTest, ServerRowsStartWithTheTwelveDocumentedVisibleKeysInOrder) {
    constexpr std::array<std::string_view, 12> k_first{
        "server_name",   "map_path",    "game_mode",        "max_players",
        "score_limit",   "match_limit", "map_time_limit_s", "time_limit_s",
        "friendly_fire", "warmup_s",    "intermission_s",   "record_replays",
    };
    std::vector<FieldDescriptor const*> const rows = serverRows();
    ASSERT_GT(rows.size(), k_first.size());
    for (std::size_t i = 0; i < k_first.size(); ++i) {
        EXPECT_EQ(rows[i]->key, k_first[i]) << i;
        EXPECT_FALSE(rows[i]->advanced) << rows[i]->key;
    }
}

TEST(GameConfigTest, ServerRowsAfterTheTwelfthAreAdvancedFromMaxSpectatorsToServerClamp) {
    std::vector<FieldDescriptor const*> const rows = serverRows();
    ASSERT_GT(rows.size(), 12u);
    for (std::size_t i = 12; i < rows.size(); ++i) {
        EXPECT_TRUE(rows[i]->advanced) << rows[i]->key;
    }
    EXPECT_EQ(rows[12]->key, "max_spectators");
    EXPECT_EQ(rows.back()->key, "server_clamp");
}

TEST(GameConfigTest, EveryServerRowHasAOneLineHelpText) {
    for (FieldDescriptor const* row : serverRows()) {
        EXPECT_FALSE(row->help.empty()) << row->key;
        EXPECT_EQ(row->help.find('\n'), std::string_view::npos) << row->key;
        EXPECT_EQ(row->help.find('\r'), std::string_view::npos) << row->key;
    }
}

// -- spectator_delay_s ------------------------------------------------

TEST(GameConfigTest, SpectatorDelayDefaultsToNoDelayAndParsesItsWholeRange) {
    EXPECT_EQ(GameConfig{}.spectator_delay_s, 0);
    for (int const value : {0, 1, 60, 299, 300}) {
        GameConfig base;
        base.spectator_delay_s = 17;
        DomainParseResult const parsed = parseGameConfigDomain(
            ConfigSection::k_server, "spectator_delay_s = " + std::to_string(value) + "\n", base);
        EXPECT_TRUE(parsed.ok()) << value;
        EXPECT_TRUE(parsed.warnings.empty()) << value;
        EXPECT_EQ(parsed.config.spectator_delay_s, value);
    }
}

TEST(GameConfigTest, SpectatorDelayOutOfRangeOrNonIntegerKeepsZeroWithOneNote) {
    for (std::string const bad : {"-1", "301", "abc", "1.5"}) {
        DomainParseResult const parsed =
            parseGameConfigDomain(ConfigSection::k_server, "spectator_delay_s = " + bad + "\n");
        EXPECT_EQ(parsed.config.spectator_delay_s, 0) << bad;
        ASSERT_EQ(parsed.warnings.size(), 1u) << bad;
        std::string const& note = parsed.warnings.front();
        EXPECT_NE(note.find("spectator_delay_s"), std::string::npos) << note;
        EXPECT_NE(note.find("allowed [0, 300]"), std::string::npos) << note;
    }
}

TEST(GameConfigTest, SpectatorDelayRoundTripsThroughTheServerDomain) {
    for (int const value : {0, 60, 300}) {
        GameConfig custom;
        custom.spectator_delay_s = value;
        GameConfig base;
        base.spectator_delay_s = 17;
        DomainParseResult const round =
            parseGameConfigDomain(ConfigSection::k_server,
                                  serializeGameConfigDomain(ConfigSection::k_server, custom), base);
        EXPECT_TRUE(round.ok());
        EXPECT_TRUE(round.warnings.empty());
        EXPECT_EQ(round.config.spectator_delay_s, value);
    }
}

TEST(GameConfigTest, SpectatorDelayIsAnAdvancedServerIntRowDirectlyAfterRespawnDelay) {
    std::vector<FieldDescriptor const*> const rows = serverRows();
    auto const it = std::find_if(rows.begin(), rows.end(), [](FieldDescriptor const* f) {
        return f->key == "spectator_delay_s";
    });
    ASSERT_NE(it, rows.end());
    EXPECT_TRUE((*it)->advanced);
    EXPECT_FALSE((*it)->hidden);
    EXPECT_FALSE((*it)->help.empty());
    EXPECT_EQ((*it)->help.find('\n'), std::string_view::npos);
    IntField const* field = std::get_if<IntField>(&(*it)->spec);
    ASSERT_NE(field, nullptr);
    EXPECT_EQ(field->member, &GameConfig::spectator_delay_s);
    ASSERT_NE(it, rows.begin());
    EXPECT_EQ((*std::prev(it))->key, "respawn_delay_s");
}

// -- max_spectators ---------------------------------------------------

TEST(GameConfigTest, MaxSpectatorsParsesItsWholeRange) {
    for (int const value : {0, 1, k_max_players_limit - 1, k_max_players_limit}) {
        DomainParseResult const parsed = parseGameConfigDomain(
            ConfigSection::k_server, "max_spectators = " + std::to_string(value) + "\n");
        EXPECT_TRUE(parsed.ok()) << value;
        EXPECT_TRUE(parsed.warnings.empty()) << value;
        EXPECT_EQ(parsed.config.max_spectators, value);
    }
}

TEST(GameConfigTest, MaxSpectatorsMissingFromTheFileKeepsTheDefault) {
    DomainParseResult const parsed =
        parseGameConfigDomain(ConfigSection::k_server, "max_players = 12\n");
    EXPECT_TRUE(parsed.warnings.empty());
    EXPECT_EQ(parsed.config.max_players, 12);
    EXPECT_EQ(parsed.config.max_spectators, k_default_max_spectators);
}

TEST(GameConfigTest, MaxSpectatorsOutOfRangeOrNonIntegerKeepsTheDefaultWithOneNote) {
    std::string const allowed = "allowed [0, " + std::to_string(k_max_players_limit) + "]";
    for (std::string const& bad :
         {std::string("-1"), std::to_string(k_max_players_limit + 1), std::string("many")}) {
        DomainParseResult const parsed =
            parseGameConfigDomain(ConfigSection::k_server, "max_spectators = " + bad + "\n");
        EXPECT_EQ(parsed.config.max_spectators, k_default_max_spectators) << bad;
        ASSERT_EQ(parsed.warnings.size(), 1u) << bad;
        std::string const& note = parsed.warnings.front();
        EXPECT_NE(note.find("max_spectators"), std::string::npos) << note;
        EXPECT_NE(note.find(allowed), std::string::npos) << note;
    }
}

TEST(GameConfigTest, MaxSpectatorsRoundTripsThroughTheServerDomain) {
    for (int const value : {0, k_default_max_spectators + 5, k_max_players_limit}) {
        GameConfig custom;
        custom.max_spectators = value;
        DomainParseResult const round = parseGameConfigDomain(
            ConfigSection::k_server, serializeGameConfigDomain(ConfigSection::k_server, custom));
        EXPECT_TRUE(round.ok()) << value;
        EXPECT_TRUE(round.warnings.empty()) << value;
        EXPECT_EQ(round.config.max_spectators, value);
    }
}

// The two loaders of a whole config, each reading the set `name` of `dir`.
struct ConfigLoader {
    char const* what;
    GameConfig (*load)(std::string const& dir, std::string const& name,
                       std::vector<std::string>* warnings);
};

constexpr std::array<ConfigLoader, 2> k_config_loaders{{
    {"loadGameConfigNamedSet",
     [](std::string const& dir, std::string const& name, std::vector<std::string>* warnings) {
         return loadGameConfigNamedSet(dir, name, warnings);
     }},
    {"readGameConfigFromDomains",
     [](std::string const& dir, std::string const& name, std::vector<std::string>* warnings) {
         EXPECT_TRUE(writeActiveSelectionForName(dir, name));
         return readGameConfigFromDomains(dir, warnings);
     }},
}};

TEST(ConnectionLimitConfigTest, BothLoadersWarnOnceForAPairThatDoesNotFitAndKeepBothValues) {
    GameConfig custom;
    custom.max_players = k_max_players_limit;
    custom.max_spectators = k_max_connections - k_max_players_limit + 1;
    for (ConfigLoader const& loader : k_config_loaders) {
        std::string const dir = freshNamedSetDir("connection_limit_over");
        writeNamedSet(dir, "crowd", custom);
        std::vector<std::string> warnings;
        GameConfig const loaded = loader.load(dir, "crowd", &warnings);
        EXPECT_EQ(warnings, std::vector<std::string>{*connectionLimitWarning(
                                custom.max_players, custom.max_spectators)})
            << loader.what;
        EXPECT_EQ(loaded.max_players, custom.max_players) << loader.what;
        EXPECT_EQ(loaded.max_spectators, custom.max_spectators) << loader.what;
    }
}

TEST(ConnectionLimitConfigTest, BothLoadersAddNothingForAPairThatJustFits) {
    GameConfig custom;
    custom.max_players = k_max_players_limit;
    custom.max_spectators = k_max_connections - k_max_players_limit;
    for (ConfigLoader const& loader : k_config_loaders) {
        std::string const dir = freshNamedSetDir("connection_limit_fits");
        writeNamedSet(dir, "crowd", custom);
        std::vector<std::string> warnings;
        GameConfig const loaded = loader.load(dir, "crowd", &warnings);
        EXPECT_EQ(warnings, std::vector<std::string>{}) << loader.what;
        EXPECT_EQ(loaded.max_spectators, custom.max_spectators) << loader.what;
    }
}

TEST(ConnectionLimitConfigTest, BothLoadersPutTheFlagHoldWarningBeforeIt) {
    GameConfig custom;
    custom.game_mode = "tdm";
    custom.flag_hold_score = 3;
    custom.max_players = k_max_players_limit;
    custom.max_spectators = k_max_players_limit;
    std::vector<std::string> const expected = {
        *flagHoldScoreWarning(custom),
        *connectionLimitWarning(custom.max_players, custom.max_spectators)};
    for (ConfigLoader const& loader : k_config_loaders) {
        std::string const dir = freshNamedSetDir("connection_limit_and_hold");
        writeNamedSet(dir, "crowd", custom);
        std::vector<std::string> warnings;
        (void)loader.load(dir, "crowd", &warnings);
        EXPECT_EQ(warnings, expected) << loader.what;
    }
}

TEST(GameConfigTest, AdminPasswordIsAnAdvancedServerStringRowDirectlyBeforeServerClamp) {
    std::vector<FieldDescriptor const*> const rows = serverRows();
    auto const it = std::find_if(rows.begin(), rows.end(), [](FieldDescriptor const* f) {
        return f->key == "admin_password";
    });
    ASSERT_NE(it, rows.end());
    EXPECT_TRUE((*it)->advanced);
    EXPECT_FALSE((*it)->help.empty());
    StringField const* field = std::get_if<StringField>(&(*it)->spec);
    ASSERT_NE(field, nullptr);
    EXPECT_EQ(field->member, &GameConfig::admin_password);
    ASSERT_NE(std::next(it), rows.end());
    EXPECT_EQ((*std::next(it))->key, "server_clamp");
}

TEST(GameConfigTest, AdminPasswordParsesAndRoundTripsThroughTheServerDomain) {
    std::vector<std::string> warnings;
    GameConfig const parsed = parseGameConfig("admin_password = s3cret\n", &warnings);
    EXPECT_TRUE(warnings.empty()) << (warnings.empty() ? std::string{} : warnings.front());
    EXPECT_EQ(parsed.admin_password, "s3cret");
    EXPECT_EQ(parseGameConfig(serializeGameConfig(parsed), &warnings).admin_password, "s3cret");
    DomainParseResult const server = parseGameConfigDomain(
        ConfigSection::k_server, serializeGameConfigDomain(ConfigSection::k_server, parsed));
    EXPECT_TRUE(server.ok());
    EXPECT_EQ(server.config.admin_password, "s3cret");
}

TEST(GameConfigTest, TheDefaultAdminPasswordIsEmpty) {
    EXPECT_TRUE(GameConfig{}.admin_password.empty());
}

TEST(GameConfigTest, AnEmptyAdminPasswordParsesEmptyAndRoundTrips) {
    std::vector<std::string> warnings;
    GameConfig const off = parseGameConfig("admin_password =\n", &warnings);
    EXPECT_TRUE(warnings.empty()) << (warnings.empty() ? std::string{} : warnings.front());
    EXPECT_TRUE(off.admin_password.empty());
    EXPECT_TRUE(parseGameConfig(serializeGameConfig(off), &warnings).admin_password.empty());
    EXPECT_TRUE(warnings.empty()) << (warnings.empty() ? std::string{} : warnings.front());
}

// The JSON string escaping configSchemaJson's Doxygen names for a help text.
std::string jsonEscaped(std::string_view text) {
    std::string out;
    for (char const c : text) {
        if (c == '"' || c == '\\') {
            out += '\\';
            out += c;
        } else if (c == '\n') {
            out += "\\n";
        } else {
            out += c;
        }
    }
    return out;
}

TEST(GameConfigTest, ConfigSchemaJsonCarriesModesExactlyWhereSomeModeSkipsTheField) {
    std::string const schema = configSchemaJson();
    std::size_t with_modes = 0;
    for (FieldDescriptor const& field : fieldDescriptors()) {
        std::string const object = schemaObjectFor(schema, std::string(field.key));
        ASSERT_FALSE(object.empty()) << field.key;
        std::vector<std::string> expected;
        bool skipped = false;
        for (ModeKind const kind : k_all_mode_kinds) {
            if (fieldAppliesToMode(field.key, kind)) {
                expected.emplace_back(modeName(kind));
            } else {
                skipped = true;
            }
        }
        if (skipped) {
            ++with_modes;
            ASSERT_NE(object.find("\"modes\":["), std::string::npos) << object;
            EXPECT_EQ(schemaArrayTokens(object, "modes"), expected) << field.key;
        } else {
            EXPECT_EQ(object.find("\"modes\""), std::string::npos) << object;
        }
    }
    EXPECT_GT(with_modes, 0u);
}

TEST(GameConfigTest, ConfigSchemaJsonCarriesHelpExactlyWhereTheDescriptorHasIt) {
    std::string const schema = configSchemaJson();
    for (FieldDescriptor const& field : fieldDescriptors()) {
        std::string const object = schemaObjectFor(schema, std::string(field.key));
        ASSERT_FALSE(object.empty()) << field.key;
        if (field.help.empty()) {
            EXPECT_EQ(object.find("\"help\""), std::string::npos) << object;
        } else {
            EXPECT_NE(object.find("\"help\":\"" + jsonEscaped(field.help) + "\""),
                      std::string::npos)
                << object;
        }
    }
}

TEST(GameConfigTest, ConfigSchemaJsonMarksMaxSpectatorsAdvancedWithItsHelp) {
    std::vector<FieldDescriptor const*> const rows = serverRows();
    auto const it = std::find_if(rows.begin(), rows.end(), [](FieldDescriptor const* f) {
        return f->key == "max_spectators";
    });
    ASSERT_NE(it, rows.end());
    ASSERT_FALSE((*it)->help.empty());
    std::string const object = schemaObjectFor(configSchemaJson(), "max_spectators");
    EXPECT_NE(object.find("\"advanced\":true"), std::string::npos) << object;
    EXPECT_NE(object.find("\"help\":\"" + jsonEscaped((*it)->help) + "\""), std::string::npos)
        << object;
}

TEST(GameConfigTest, ConfigSchemaJsonOrdersHiddenAdvancedModesHelpAfterDefault) {
    std::string const schema = configSchemaJson();
    std::size_t objects_with_several = 0;
    for (FieldDescriptor const& field : fieldDescriptors()) {
        std::string const object = schemaObjectFor(schema, std::string(field.key));
        std::size_t const def = object.find("\"default\":");
        ASSERT_NE(def, std::string::npos) << object;
        std::size_t previous = def;
        std::size_t present = 0;
        for (char const* mark : {"\"hidden\":", "\"advanced\":", "\"modes\":", "\"help\":"}) {
            std::size_t const pos = object.find(mark);
            if (pos == std::string::npos) continue;
            ++present;
            EXPECT_GT(pos, previous) << field.key << " " << mark << " in " << object;
            previous = pos;
        }
        if (present > 1) ++objects_with_several;
    }
    EXPECT_GT(objects_with_several, 0u);
}

TEST(GameConfigTest, DefaultServerDomainListsEveryServerKeyOnceInRowOrderAndRoundTrips) {
    GameConfig const defaults;
    std::string const text = "\n" + serializeGameConfigDomain(ConfigSection::k_server, defaults);
    std::size_t last = 0;
    for (FieldDescriptor const* row : serverRows()) {
        std::string const key(row->key);
        EXPECT_EQ(linesForKey(text, key), 1u) << key;
        std::size_t const at = text.find("\n" + key + " =");
        ASSERT_NE(at, std::string::npos) << key;
        EXPECT_GE(at, last) << key;
        last = at;
    }
    std::string const body = text.substr(1);
    DomainParseResult const parsed = parseGameConfigDomain(ConfigSection::k_server, body);
    EXPECT_TRUE(parsed.ok());
    EXPECT_TRUE(parsed.warnings.empty());
    EXPECT_EQ(serializeGameConfigDomain(ConfigSection::k_server, parsed.config), body);
}

// mesh_quality: a graphics-domain enum, "high" (the default) or "ultra"; anything else warns and
// keeps the default.
TEST(GameConfigMeshQualityTest, BothTokensParseWithoutWarning) {
    for (std::string_view const token : {"high", "ultra"}) {
        std::vector<std::string> warnings;
        GameConfig const config =
            parseGameConfig("mesh_quality = " + std::string(token) + "\n", &warnings);
        EXPECT_TRUE(warnings.empty()) << token;
        EXPECT_EQ(config.mesh_quality, token);
    }
}

TEST(GameConfigMeshQualityTest, AnUnknownWordACaseVariantOrEmptyKeepsTheDefaultWithOneWarning) {
    for (std::string_view const value : {"low", "Ultra", ""}) {
        std::vector<std::string> warnings;
        GameConfig const config =
            parseGameConfig("mesh_quality = " + std::string(value) + "\n", &warnings);
        EXPECT_EQ(warnings.size(), 1U) << "'" << value << "'";
        EXPECT_EQ(config.mesh_quality, GameConfig{}.mesh_quality) << "'" << value << "'";
    }
}

TEST(GameConfigMeshQualityTest, DefaultsSerializeAMeshQualityLineWithTheDefault) {
    std::string const text = serializeGameConfig(GameConfig{});
    EXPECT_NE(text.find("mesh_quality"), std::string::npos) << text;
    std::vector<std::string> warnings;
    EXPECT_EQ(parseGameConfig(text, &warnings).mesh_quality, GameConfig{}.mesh_quality);
}

TEST(GameConfigMeshQualityTest, SerializeThenParseIsAFixedPointForBothValues) {
    for (std::string_view const token : {"high", "ultra"}) {
        GameConfig config;
        config.mesh_quality = std::string(token);
        std::vector<std::string> warnings;
        GameConfig const round = parseGameConfig(serializeGameConfig(config), &warnings);
        EXPECT_TRUE(warnings.empty()) << token;
        EXPECT_EQ(round.mesh_quality, token);
        EXPECT_EQ(serializeGameConfig(round), serializeGameConfig(config)) << token;
    }
}

TEST(GameConfigMeshQualityTest, IsAGraphicsEnumOfHighThenUltra) {
    auto const& descriptors = fieldDescriptors();
    auto const it = std::find_if(descriptors.begin(), descriptors.end(),
                                 [](FieldDescriptor const& f) { return f.key == "mesh_quality"; });
    ASSERT_NE(it, descriptors.end());
    EXPECT_EQ(it->section, ConfigSection::k_graphics);
    EnumField const* field = std::get_if<EnumField>(&it->spec);
    ASSERT_NE(field, nullptr);
    EXPECT_EQ(field->member, &GameConfig::mesh_quality);
    std::vector<std::string_view> const expected = {"high", "ultra"};
    EXPECT_EQ(field->choices, expected);
}

TEST(GameConfigMeshQualityTest, SchemaHasAnEntryWithBothChoices) {
    std::string const schema = configSchemaJson();
    std::size_t const pos = schema.find("\"key\":\"mesh_quality\"");
    ASSERT_NE(pos, std::string::npos) << schema;
    std::size_t const next = schema.find("\"key\":\"", pos + 1);
    std::string const entry =
        schema.substr(pos, next == std::string::npos ? std::string::npos : next - pos);
    EXPECT_NE(entry.find("\"high\""), std::string::npos) << entry;
    EXPECT_NE(entry.find("\"ultra\""), std::string::npos) << entry;
}

// -- Retired dev_blast_push_t2 key ---------------------------------

// A config written before the key was retired still loads: the key is an unknown key, so it
// warns once and leaves every field at its default (compared through the serialized form,
// which writes every field).
TEST(GameConfigRetiredKeyTest, DevBlastPushT2IsAnUnknownKeyThatWarnsOnceAndKeepsDefaults) {
    std::vector<std::string> warnings;
    GameConfig const parsed = parseGameConfig("dev_blast_push_t2 = true\n", &warnings);
    EXPECT_EQ(warnings.size(), 1U);
    EXPECT_EQ(serializeGameConfig(parsed), serializeGameConfig(GameConfig{}));
}

TEST(GameConfigRetiredKeyTest, SerializedDefaultsDoNotWriteDevBlastPushT2) {
    EXPECT_EQ(serializeGameConfig(GameConfig{}).find("dev_blast_push_t2"), std::string::npos);
}

// --- player_gender --------------------------------------------------------------

TEST(GameConfigTest, PlayerGenderDefaultsToMale) { EXPECT_EQ(GameConfig{}.player_gender, "male"); }

TEST(GameConfigTest, PlayerGenderParsesEachTokenWithoutAWarning) {
    for (std::string const token : {"female", "male"}) {
        DomainParseResult const result =
            parseGameConfigDomain(ConfigSection::k_game, "player_gender = " + token + "\n");
        EXPECT_TRUE(result.warnings.empty()) << token;
        EXPECT_EQ(result.config.player_gender, token);
    }
}

TEST(GameConfigTest, PlayerGenderRejectsAnyOtherTokenWithOneWarningAndKeepsMale) {
    for (std::string const token : {"Female", "f", "", "other"}) {
        DomainParseResult const result =
            parseGameConfigDomain(ConfigSection::k_game, "player_gender = " + token + "\n");
        EXPECT_EQ(result.warnings.size(), 1u) << "'" << token << "'";
        EXPECT_EQ(result.config.player_gender, "male") << "'" << token << "'";
    }
}

TEST(GameConfigTest, PlayerGenderMissingFromTheGameFileKeepsMale) {
    DomainParseResult const result =
        parseGameConfigDomain(ConfigSection::k_game, "speed_unit = kmh\n");
    EXPECT_TRUE(result.warnings.empty());
    EXPECT_EQ(result.config.player_gender, "male");
}

TEST(GameConfigTest, PlayerGenderInThePlayerFileIsRejectedAsAnotherDomainsKey) {
    DomainParseResult const result =
        parseGameConfigDomain(ConfigSection::k_player, "player_gender = female\n");
    EXPECT_FALSE(result.ok());
    EXPECT_EQ(result.config.player_gender, "male");
}

TEST(GameConfigTest, PlayerGenderRoundTripsThroughTheGameDomainForEachValue) {
    for (std::string const token : {"female", "male"}) {
        GameConfig custom;
        custom.player_gender = token;
        DomainParseResult const again = parseGameConfigDomain(
            ConfigSection::k_game, serializeGameConfigDomain(ConfigSection::k_game, custom));
        EXPECT_TRUE(again.warnings.empty()) << token;
        EXPECT_EQ(again.config.player_gender, token);
    }
}

TEST(GameConfigTest, PlayerGenderIsAGameDomainEnumOfMaleThenFemale) {
    auto const& fields = fieldDescriptors();
    auto const it = std::find_if(fields.begin(), fields.end(),
                                 [](FieldDescriptor const& f) { return f.key == "player_gender"; });
    ASSERT_NE(it, fields.end());
    EXPECT_EQ(it->section, ConfigSection::k_game);
    EnumField const* const spec = std::get_if<EnumField>(&it->spec);
    ASSERT_NE(spec, nullptr);
    EXPECT_EQ(spec->choices, (std::vector<std::string_view>{genderName(Gender::k_male),
                                                            genderName(Gender::k_female)}));
    EXPECT_TRUE(spec->unlisted.empty());
}

TEST(GameConfigTest, ConfigSchemaJsonPlayerGenderIsAMaleFemaleEnumDefaultingToMale) {
    std::string const object = schemaObjectFor(configSchemaJson(), "player_gender");
    ASSERT_FALSE(object.empty());
    EXPECT_EQ(schemaArrayTokens(object, "choices"), (std::vector<std::string>{"male", "female"}))
        << object;
    EXPECT_NE(object.find("\"default\":\"male\""), std::string::npos) << object;
    EXPECT_EQ(object.find("\"unlisted\""), std::string::npos) << object;
    EXPECT_NE(object.find(std::string(configSectionName(ConfigSection::k_game))), std::string::npos)
        << object;
}

// -- Reading the merged selection without writing -------------------------------------------------

// One state of a config folder: the selected name and its player files.
struct PlayerFileState {
    std::string what;
    std::string selected;
    std::map<std::string, std::string> player_files;  // name to text
    std::string stored_uid;                           // what the selected name's own file holds
};

std::vector<PlayerFileState> playerFileStates() {
    std::string const alice = "player_name = Alice\n";
    std::string const with_uid = "player_name = Shipped\nplayer_uid = deadbeefcafef00d\n";
    std::string const own_uid = "0123456789abcdef";
    return {
        {"a stored uid", "alice", {{"alice", alice + "player_uid = " + own_uid + "\n"}}, own_uid},
        {"a stored uid beside default's",
         "alice",
         {{"alice", alice + "player_uid = " + own_uid + "\n"}, {"default", with_uid}},
         own_uid},
        {"a file without a uid", "alice", {{"alice", alice}, {"default", with_uid}}, ""},
        {"a file with an empty uid",
         "alice",
         {{"alice", alice + "player_uid = \n"}, {"default", with_uid}},
         ""},
        {"a missing file, default's stands in", "alice", {{"default", with_uid}}, ""},
        {"no player file at all", "alice", {}, ""},
        {"default itself with a uid", "default", {{"default", with_uid}}, "deadbeefcafef00d"},
        {"default itself without one", "default", {{"default", alice}}, ""}};
}

std::string playerStateDir(char const* leaf, PlayerFileState const& state) {
    std::string const dir = freshNamedSetDir(leaf);
    for (auto const& [name, text] : state.player_files) {
        writeText(dir + "/" + domainFileName(name, ConfigSection::k_player), text);
    }
    EXPECT_TRUE(writeActiveSelectionForName(dir, state.selected));
    return dir;
}

TEST(ReadGameConfigFromDomainsTest, WritesNothingAndGivesOnlyTheSelectedFilesOwnUid) {
    for (PlayerFileState const& state : playerFileStates()) {
        std::string const dir = playerStateDir("read_domains_state", state);
        auto const before = snapshotDir(dir);
        EXPECT_EQ(readGameConfigFromDomains(dir).player_uid, state.stored_uid) << state.what;
        EXPECT_EQ(snapshotDir(dir), before) << state.what;
    }
}

TEST(ReadGameConfigFromDomainsTest, DefaultsOtherValuesStandInForAMissingFile) {
    std::string const dir = freshNamedSetDir("read_domains_stand_in");
    writeText(dir + "/" + domainFileName("default", ConfigSection::k_player),
              "player_name = Shipped\nplayer_uid = deadbeefcafef00d\n");
    ASSERT_TRUE(writeActiveSelectionForName(dir, "alice"));
    GameConfig const read = readGameConfigFromDomains(dir);
    EXPECT_EQ(read.player_name, "Shipped");
    EXPECT_TRUE(read.player_uid.empty());
}

TEST(ReadGameConfigFromDomainsTest, AMissingFolderReadsAsDefaultsAndIsNotCreated) {
    std::string const dir = tempPath("read_domains_no_folder");
    removeAllIfExists(dir);
    EXPECT_EQ(serializeGameConfig(readGameConfigFromDomains(dir)),
              serializeGameConfig(GameConfig{}));
    EXPECT_FALSE(std::filesystem::exists(dir));
}

// loadGameConfigFromDomains is the read plus a uid: a stored one is kept, a missing one is minted,
// and persisted unless the selected name is default.
TEST(ReadGameConfigFromDomainsTest, LoadAddsOnlyTheMintedUid) {
    for (PlayerFileState const& state : playerFileStates()) {
        std::string const dir = playerStateDir("load_domains_state", state);
        writeText(dir + "/" + domainFileName(state.selected, ConfigSection::k_input),
                  "no_such_key = 1\nbind_jump = F1\n");
        auto const before = snapshotDir(dir);
        std::vector<std::string> read_warnings;
        std::vector<std::string> load_warnings;
        GameConfig read = readGameConfigFromDomains(dir, &read_warnings);
        GameConfig const loaded = loadGameConfigFromDomains(dir, &load_warnings);

        EXPECT_FALSE(read_warnings.empty()) << state.what;
        EXPECT_EQ(read_warnings, load_warnings) << state.what;
        EXPECT_EQ(read.bind_jump.primary, "F1") << state.what;
        EXPECT_FALSE(loaded.player_uid.empty()) << state.what;
        if (!state.stored_uid.empty()) EXPECT_EQ(loaded.player_uid, state.stored_uid) << state.what;
        read.player_uid = loaded.player_uid;
        EXPECT_EQ(serializeGameConfig(read), serializeGameConfig(loaded)) << state.what;

        if (state.selected == "default" || !state.stored_uid.empty()) {
            EXPECT_EQ(snapshotDir(dir), before) << state.what;
        } else {
            EXPECT_NE(loaded.player_uid, "deadbeefcafef00d") << state.what;
            EXPECT_EQ(readGameConfigFromDomains(dir).player_uid, loaded.player_uid)
                << state.what << ": the minted uid is persisted";
        }
    }
}

}  // namespace
}  // namespace unbound
