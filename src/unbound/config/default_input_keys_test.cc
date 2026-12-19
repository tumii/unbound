/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/config/game_config.hpp"
#include "src/unbound/config/game_config_fields.hpp"

// The default input layout is named twice: the schema defaults (GameConfig{}) and the shipped
// configs/default.input.cfg. The schema carries the designed layout, the shipped file agrees with
// it field by field, and no key drives two of the gameplay actions.
namespace unbound {
namespace {

using Binding = GameConfig::Binding;
using NamedBinding = std::pair<char const*, Binding GameConfig::*>;

std::string readFile(std::string const& path) {
    std::ifstream file(path);
    std::ostringstream text;
    text << file.rdbuf();
    return text.str();
}

void expectBinding(Binding const& actual, Binding const& expected, char const* name) {
    EXPECT_EQ(actual.primary, expected.primary) << name;
    EXPECT_EQ(actual.secondary, expected.secondary) << name;
}

// The bindings of the default-layout table, by name.
std::vector<NamedBinding> tableBindings() {
    return {
        {"bind_up_jump", &GameConfig::bind_up_jump},
        {"bind_down", &GameConfig::bind_down},
        {"bind_ski", &GameConfig::bind_ski},
        {"bind_ski_down", &GameConfig::bind_ski_down},
        {"bind_marker_laser", &GameConfig::bind_marker_laser},
        {"bind_fov_hold_in", &GameConfig::bind_fov_hold_in},
        {"bind_melee", &GameConfig::bind_melee},
        {"bind_up", &GameConfig::bind_up},
        {"bind_jump", &GameConfig::bind_jump},
        {"bind_attach", &GameConfig::bind_attach},
        {"bind_up_jet", &GameConfig::bind_up_jet},
        {"bind_up_jump_jet", &GameConfig::bind_up_jump_jet},
        {"bind_jet", &GameConfig::bind_jet},
        {"bind_fire", &GameConfig::bind_fire},
        {"bind_reload", &GameConfig::bind_reload},
    };
}

TEST(DefaultInputKeysTest, SchemaDefaultsCarryTheDesignedLayout) {
    GameConfig const d{};
    expectBinding(d.bind_up_jump, {"Left Shift", ""}, "bind_up_jump");
    expectBinding(d.bind_down, {"Left Ctrl", ""}, "bind_down");
    expectBinding(d.bind_ski, {"Space", ""}, "bind_ski");
    expectBinding(d.bind_ski_down, {"", ""}, "bind_ski_down");
    expectBinding(d.bind_marker_laser, {"Mouse Middle", ""}, "bind_marker_laser");
    expectBinding(d.bind_fov_hold_in, {"", "Mouse X1"}, "bind_fov_hold_in");
    expectBinding(d.bind_melee, {"E", "Mouse X2"}, "bind_melee");
    expectBinding(d.bind_up, {"", ""}, "bind_up");
    expectBinding(d.bind_jump, {"", ""}, "bind_jump");
    expectBinding(d.bind_attach, {"", ""}, "bind_attach");
    expectBinding(d.bind_up_jet, {"", ""}, "bind_up_jet");
    expectBinding(d.bind_up_jump_jet, {"", ""}, "bind_up_jump_jet");
    expectBinding(d.bind_jet, {"Mouse Right", ""}, "bind_jet");
    expectBinding(d.bind_fire, {"Mouse Left", ""}, "bind_fire");
    expectBinding(d.bind_reload, {"R", ""}, "bind_reload");
    EXPECT_EQ(d.attach_mode, "hold");
    EXPECT_TRUE(d.attach_with_ski);
    EXPECT_TRUE(d.jet_down_enabled);
}

TEST(DefaultInputKeysTest, ShippedInputFileMatchesTheSchemaForEveryTableField) {
    std::string const text = readFile("configs/default.input.cfg");
    ASSERT_FALSE(text.empty());
    GameConfig scrambled;
    for (auto const& [name, member] : tableBindings()) {
        scrambled.*member = {"F12", "F11"};
    }
    scrambled.attach_mode = "toggle";
    scrambled.attach_with_ski = false;
    scrambled.jet_down_enabled = false;

    DomainParseResult const parsed = parseGameConfigDomain(ConfigSection::k_input, text, scrambled);
    ASSERT_TRUE(parsed.ok());
    GameConfig const d{};
    for (auto const& [name, member] : tableBindings()) {
        expectBinding(parsed.config.*member, d.*member, name);
    }
    EXPECT_EQ(parsed.config.attach_mode, d.attach_mode);
    EXPECT_EQ(parsed.config.attach_with_ski, d.attach_with_ski);
    EXPECT_EQ(parsed.config.jet_down_enabled, d.jet_down_enabled);
}

TEST(DefaultInputKeysTest, ShippedInputFileMatchesTheSchemaForTheSummaryKey) {
    std::string const text = readFile("configs/default.input.cfg");
    ASSERT_FALSE(text.empty());
    GameConfig scrambled;
    scrambled.bind_match_summary = {"F12", "F11"};
    DomainParseResult const parsed = parseGameConfigDomain(ConfigSection::k_input, text, scrambled);
    ASSERT_TRUE(parsed.ok());
    expectBinding(parsed.config.bind_match_summary, GameConfig{}.bind_match_summary,
                  "bind_match_summary");
    EXPECT_FALSE(GameConfig{}.bind_match_summary.primary.empty());
}

// The map and loadout screens carry F1 and F2 as secondary keys beside their letters.
TEST(DefaultInputKeysTest, ScreenKeysCarryFunctionKeySecondaries) {
    GameConfig const d{};
    expectBinding(d.bind_map, {"M", "F1"}, "bind_map");
    expectBinding(d.bind_loadout_screen, {"L", "F2"}, "bind_loadout_screen");
}

TEST(DefaultInputKeysTest, ShippedInputFileMatchesTheSchemaForTheScreenKeys) {
    std::string const text = readFile("configs/default.input.cfg");
    ASSERT_FALSE(text.empty());
    GameConfig scrambled;
    scrambled.bind_map = {"F12", "F11"};
    scrambled.bind_loadout_screen = {"F12", "F11"};
    DomainParseResult const parsed = parseGameConfigDomain(ConfigSection::k_input, text, scrambled);
    ASSERT_TRUE(parsed.ok());
    GameConfig const d{};
    expectBinding(parsed.config.bind_map, d.bind_map, "bind_map");
    expectBinding(parsed.config.bind_loadout_screen, d.bind_loadout_screen, "bind_loadout_screen");
}

// Every binding of the shipped input file, parsed over a base with every binding scrambled,
// equals the schema default: the compiled layout and the shipped file name the same keys.
TEST(DefaultInputKeysTest, ShippedInputFileMatchesTheSchemaForEveryBinding) {
    std::string const text = readFile("configs/default.input.cfg");
    ASSERT_FALSE(text.empty());
    GameConfig scrambled;
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (auto const* binding = std::get_if<BindingField>(&field.spec)) {
            scrambled.*binding->member = {"F12", "F11"};
        }
    }
    DomainParseResult const parsed = parseGameConfigDomain(ConfigSection::k_input, text, scrambled);
    ASSERT_TRUE(parsed.ok());
    GameConfig const d{};
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (auto const* binding = std::get_if<BindingField>(&field.spec)) {
            std::string const key(field.key);
            expectBinding(parsed.config.*binding->member, d.*binding->member, key.c_str());
        }
    }
}

std::vector<NamedBinding> voiceGridBindings() {
    return {
        {"bind_voice_top_1", &GameConfig::bind_voice_top_1},
        {"bind_voice_top_2", &GameConfig::bind_voice_top_2},
        {"bind_voice_top_3", &GameConfig::bind_voice_top_3},
        {"bind_voice_top_4", &GameConfig::bind_voice_top_4},
        {"bind_voice_top_5", &GameConfig::bind_voice_top_5},
        {"bind_voice_mid_1", &GameConfig::bind_voice_mid_1},
        {"bind_voice_mid_2", &GameConfig::bind_voice_mid_2},
        {"bind_voice_mid_3", &GameConfig::bind_voice_mid_3},
        {"bind_voice_mid_4", &GameConfig::bind_voice_mid_4},
        {"bind_voice_mid_5", &GameConfig::bind_voice_mid_5},
        {"bind_voice_bot_1", &GameConfig::bind_voice_bot_1},
        {"bind_voice_bot_2", &GameConfig::bind_voice_bot_2},
        {"bind_voice_bot_3", &GameConfig::bind_voice_bot_3},
        {"bind_voice_bot_4", &GameConfig::bind_voice_bot_4},
        {"bind_voice_bot_5", &GameConfig::bind_voice_bot_5},
    };
}

TEST(DefaultInputKeysTest, ShippedInputFileMatchesTheSchemaForTheVoiceGrid) {
    std::string const text = readFile("configs/default.input.cfg");
    ASSERT_FALSE(text.empty());
    GameConfig scrambled;
    for (auto const& [name, member] : voiceGridBindings()) {
        scrambled.*member = {"F12", "F11"};
    }
    DomainParseResult const parsed = parseGameConfigDomain(ConfigSection::k_input, text, scrambled);
    ASSERT_TRUE(parsed.ok());
    GameConfig const d{};
    for (auto const& [name, member] : voiceGridBindings()) {
        expectBinding(parsed.config.*member, d.*member, name);
        EXPECT_FALSE((d.*member).primary.empty()) << name;
    }
}

TEST(DefaultInputKeysTest, AReboundVoiceGridKeySurvivesSerializeAndParse) {
    GameConfig config;
    config.bind_voice_mid_3 = {"K", "F7"};
    config.bind_voice_bot_5 = {"", ""};
    std::string const text = serializeGameConfigDomain(ConfigSection::k_input, config);
    DomainParseResult const parsed =
        parseGameConfigDomain(ConfigSection::k_input, text, GameConfig{});
    ASSERT_TRUE(parsed.ok());
    for (auto const& [name, member] : voiceGridBindings()) {
        expectBinding(parsed.config.*member, config.*member, name);
    }
}

TEST(DefaultInputKeysTest, NoDefaultKeyDrivesTwoGameplayActions) {
    std::vector<NamedBinding> const actions = {
        {"bind_up_jump", &GameConfig::bind_up_jump},
        {"bind_down", &GameConfig::bind_down},
        {"bind_ski", &GameConfig::bind_ski},
        {"bind_jet", &GameConfig::bind_jet},
        {"bind_fire", &GameConfig::bind_fire},
        {"bind_marker_laser", &GameConfig::bind_marker_laser},
        {"bind_fov_hold_in", &GameConfig::bind_fov_hold_in},
        {"bind_melee", &GameConfig::bind_melee},
        {"bind_trajectory_preview", &GameConfig::bind_trajectory_preview},
        {"bind_throw", &GameConfig::bind_throw},
        {"bind_reload", &GameConfig::bind_reload},
        {"bind_weapon_last", &GameConfig::bind_weapon_last},
        {"bind_toggle_view", &GameConfig::bind_toggle_view},
        {"bind_voice_menu", &GameConfig::bind_voice_menu},
        {"bind_move_left", &GameConfig::bind_move_left},
        {"bind_move_right", &GameConfig::bind_move_right},
        {"bind_move_forward", &GameConfig::bind_move_forward},
        {"bind_move_back", &GameConfig::bind_move_back},
        {"bind_weapon_slot_1", &GameConfig::bind_weapon_slot_1},
        {"bind_weapon_slot_2", &GameConfig::bind_weapon_slot_2},
        {"bind_weapon_slot_3", &GameConfig::bind_weapon_slot_3},
        {"bind_weapon_slot_4", &GameConfig::bind_weapon_slot_4},
        {"bind_open_menu", &GameConfig::bind_open_menu},
        {"bind_respawn", &GameConfig::bind_respawn},
        {"bind_map", &GameConfig::bind_map},
        {"bind_loadout_screen", &GameConfig::bind_loadout_screen},
        {"bind_match_summary", &GameConfig::bind_match_summary},
        {"bind_chat", &GameConfig::bind_chat},
        {"bind_chat_team", &GameConfig::bind_chat_team},
    };
    GameConfig const d{};
    std::map<std::string, std::string> owner;
    for (auto const& [name, member] : actions) {
        for (std::string const& key : {(d.*member).primary, (d.*member).secondary}) {
            if (key.empty()) {
                continue;
            }
            auto const [it, inserted] = owner.emplace(key, name);
            EXPECT_TRUE(inserted) << key << " is bound to both " << it->second << " and " << name;
        }
    }
}

}  // namespace
}  // namespace unbound
