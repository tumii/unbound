/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/serve/first_start.hpp"

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <sstream>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <variant>

#include "src/unbound/config/game_config_fields.hpp"
#include "src/unbound/config/player_set.hpp"
#include "src/unbound/render/hud_layout.hpp"
#include "src/unbound/render/ui_scale.hpp"
#include "unbound/common/gender.hpp"

namespace unbound {

namespace {

constexpr std::string_view k_hud_element_prefix = "hud_element_";
constexpr std::size_t k_hud_line_count = 64;

/// \brief `text` without leading and trailing space, tab, CR, LF, VT and FF.
std::string trimWhitespace(std::string const& text) {
    constexpr std::string_view k_whitespace = " \t\r\n\v\f";
    std::size_t const begin = text.find_first_not_of(k_whitespace);
    if (begin == std::string::npos) return {};
    std::size_t const end = text.find_last_not_of(k_whitespace);
    return text.substr(begin, end - begin + 1);
}

/// \brief Whether `value` is a colour channel, 0..255.
bool isChannel(int value) { return value >= 0 && value <= 255; }

/// \brief The GameConfig members of hud_element_1..64 in index order, from fieldDescriptors();
///   nullptr for an index the schema lacks.
std::vector<std::string GameConfig::*> hudElementMembers() {
    std::vector<std::string GameConfig::*> members(k_hud_line_count, nullptr);
    for (FieldDescriptor const& descriptor : fieldDescriptors()) {
        if (!descriptor.key.starts_with(k_hud_element_prefix)) continue;
        StringField const* field = std::get_if<StringField>(&descriptor.spec);
        if (field == nullptr) continue;
        std::string_view const number = descriptor.key.substr(k_hud_element_prefix.size());
        std::size_t index = 0;
        for (char const digit : number)
            index = (index * 10) + static_cast<std::size_t>(digit - '0');
        if (index >= 1 && index <= k_hud_line_count) members[index - 1] = field->member;
    }
    return members;
}

/// \brief Copies the field `spec` names from `source` into `target` (all three channels of a
///   colour).
void copyField(FieldSpec const& spec, GameConfig& target, GameConfig const& source) {
    std::visit(
        [&](auto const& field) {
            using Field = std::decay_t<decltype(field)>;
            if constexpr (std::is_same_v<Field, ColorField>) {
                target.*field.r = source.*field.r;
                target.*field.g = source.*field.g;
                target.*field.b = source.*field.b;
            } else {
                target.*field.member = source.*field.member;
            }
        },
        spec);
}

/// \brief The whole text of the file at `path`; empty when it cannot be read.
std::string readFile(std::string const& path) {
    std::ifstream file(path);
    std::ostringstream text;
    text << file.rdbuf();
    return text.str();
}

}  // namespace

bool firstStartNeeded(std::string const& dir) {
    std::error_code ec;
    return !std::filesystem::exists(dir + "/active.cfg", ec);
}

std::optional<std::string> createPlayerSet(std::string const& dir, std::string const& name,
                                           std::array<int, 3> suit_rgb,
                                           std::array<int, 3> effect_rgb, Gender gender) {
    std::string const trimmed = trimWhitespace(name);
    if (trimmed.empty()) return std::nullopt;
    if (!std::ranges::all_of(suit_rgb, isChannel) || !std::ranges::all_of(effect_rgb, isChannel)) {
        return std::nullopt;
    }
    GameConfig config = freshPlayerConfig(dir);
    config.player_name = trimmed;
    config.player_color_r = suit_rgb[0];
    config.player_color_g = suit_rgb[1];
    config.player_color_b = suit_rgb[2];
    config.effect_color_r = effect_rgb[0];
    config.effect_color_g = effect_rgb[1];
    config.effect_color_b = effect_rgb[2];
    config.player_gender = std::string(genderName(gender));
    config.player_uid = generatePlayerUid();
    std::string const slug = uniqueConfigName(dir, configNameFromPlayerName(trimmed));
    bool const slug_taken = std::ranges::any_of(allConfigSections(), [&](ConfigSection domain) {
        std::error_code ec;
        return std::filesystem::exists(dir + "/" + domainFileName(slug, domain), ec);
    });
    if (slug_taken) return std::nullopt;
    if (!installPlayerConfig(dir, slug, config)) return std::nullopt;
    return slug;
}

GameConfig applyDisplaySetup(GameConfig config, int width, int height, WindowMode mode,
                             DetailLevel detail, int ui_scale_percent) {
    GameConfig const schema;
    config.window_width = width;
    config.window_height = height;
    config.window_mode = std::string(windowModeToken(mode));
    config.ui_scale_percent = ui_scale_percent;
    config.render_mode = "3d";
    switch (detail) {
        case DetailLevel::k_low:
            config.glow_percent = 0;
            config.local_lights = 0;
            config.suit_model = "capsule";
            config.death_debris = false;
            break;
        case DetailLevel::k_medium:
            config.glow_percent = schema.glow_percent;
            config.local_lights = schema.local_lights;
            config.suit_model = "body";
            config.death_debris = true;
            break;
        case DetailLevel::k_high:
            config.glow_percent = schema.glow_percent;
            config.local_lights = schema.local_lights;
            config.suit_model = "mesh";
            config.death_debris = true;
            break;
    }

    std::vector<std::string GameConfig::*> const members = hudElementMembers();
    std::array<std::string, 64> lines;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        if (members[i] != nullptr) lines[i] = config.*members[i];
    }
    render::UiViewport const ui = render::uiViewport(width, height, ui_scale_percent);
    render::HudFit const fit = render::fitHudLines(lines, ui.width, ui.height);
    for (std::size_t i = 0; i < lines.size(); ++i) {
        if (members[i] != nullptr) config.*members[i] = fit.lines[i];
    }
    return config;
}

GameConfig applyKeyScheme(GameConfig config, GameConfig const& defaults, KeyScheme scheme) {
    for (FieldDescriptor const& descriptor : fieldDescriptors()) {
        if (descriptor.section == ConfigSection::k_input) {
            copyField(descriptor.spec, config, defaults);
        }
    }
    if (scheme == KeyScheme::k_simplified) {
        config.bind_up_jump_jet = {.primary = "Mouse Right", .secondary = ""};
        config.bind_ski = {.primary = "Space", .secondary = ""};
        for (GameConfig::Binding GameConfig::* const unbound_member :
             {&GameConfig::bind_jet, &GameConfig::bind_up_jump, &GameConfig::bind_ski_down,
              &GameConfig::bind_up, &GameConfig::bind_down}) {
            config.*unbound_member = {.primary = "", .secondary = ""};
        }
        config.jet_down_enabled = false;
        config.attach_mode = "hold";
        config.attach_with_ski = true;
    }
    return config;
}

GameConfig applyKeyWizard(GameConfig config, GameConfig const& defaults, KeyWizardAnswers answers) {
    for (FieldDescriptor const& descriptor : fieldDescriptors()) {
        if (descriptor.section == ConfigSection::k_input) {
            copyField(descriptor.spec, config, defaults);
        }
    }
    GameConfig::Binding const unbound_key{.primary = "", .secondary = ""};
    if (answers.jet_up) {
        if (answers.jet_jump) {
            config.bind_up_jump_jet = defaults.bind_jet;
        } else {
            config.bind_up_jet = defaults.bind_jet;
        }
        config.bind_jet = unbound_key;
    }
    if (!answers.down_jet) {
        config.jet_down_enabled = false;
        config.bind_down = unbound_key;
        config.bind_ski_down = unbound_key;
    } else {
        config.jet_down_enabled = true;
        if (answers.ski_down) {
            config.bind_ski_down = defaults.bind_ski;
            config.bind_ski = unbound_key;
            config.bind_down = unbound_key;
        }
    }
    return config;
}

GameConfig applyVeteranSetup(GameConfig config, GameConfig const& tutorial,
                             GameConfig const& defaults) {
    config.tutorial_completed = true;
    if (domainDiffers(ConfigSection::k_loadouts, config, tutorial)) return config;
    for (FieldDescriptor const& descriptor : fieldDescriptors()) {
        if (descriptor.section == ConfigSection::k_loadouts) {
            copyField(descriptor.spec, config, defaults);
        }
    }
    return config;
}

std::vector<PlayerEntry> listPlayers(std::string const& dir) {
    std::vector<PlayerEntry> players;
    for (std::string const& config_name : discoverConfigNames(dir, ConfigSection::k_player)) {
        if (isProtectedConfigName(config_name)) continue;
        std::string const path = dir + "/" + domainFileName(config_name, ConfigSection::k_player);
        std::error_code ec;
        if (!std::filesystem::is_regular_file(path, ec)) continue;
        GameConfig const parsed =
            parseGameConfigDomain(ConfigSection::k_player, readFile(path)).config;
        players.push_back(PlayerEntry{
            .config_name = config_name,
            .player_name = parsed.player_name,
            .suit_rgb = {parsed.player_color_r, parsed.player_color_g, parsed.player_color_b},
            .effect_rgb = {parsed.effect_color_r, parsed.effect_color_g, parsed.effect_color_b},
        });
    }
    std::ranges::sort(players, {}, &PlayerEntry::config_name);
    return players;
}

bool isKnownPlayer(std::string const& dir, std::string const& config_name) {
    if (!isValidConfigName(config_name) || isProtectedConfigName(config_name)) return false;
    std::error_code ec;
    return std::filesystem::is_regular_file(
        dir + "/" + domainFileName(config_name, ConfigSection::k_player), ec);
}

bool selectPlayer(std::string const& dir, std::string const& config_name) {
    if (!isKnownPlayer(dir, config_name)) return false;
    static_cast<void>(ensureNamedConfigFiles(dir, config_name));
    if (!writeActiveSelectionForName(dir, config_name)) return false;
    std::error_code ec;
    bool const files_present = std::ranges::all_of(allConfigSections(), [&](ConfigSection domain) {
        return std::filesystem::is_regular_file(dir + "/" + domainFileName(config_name, domain),
                                                ec);
    });
    std::map<ConfigSection, std::string> const selection = readActiveSelection(dir);
    bool const selected = std::ranges::all_of(
        selection, [&](auto const& entry) { return entry.second == config_name; });
    return files_present && selected;
}

}  // namespace unbound
