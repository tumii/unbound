/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/config/game_config.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <random>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <type_traits>
#include <variant>
#include <vector>

#include "src/unbound/config/game_config_fields.hpp"

namespace unbound {

ModeRules modeRulesFromConfig(GameConfig const& config) {
    ModeKind const kind = modeKindFromName(config.game_mode).value_or(ModeKind::k_roam);

    ModeRules rules = rulesFor(kind);
    if (config.team_count > 0) rules.team_count = static_cast<std::uint8_t>(config.team_count);
    if (config.score_limit > 0) rules.score_limit = static_cast<std::uint32_t>(config.score_limit);
    if (config.match_limit > 0) rules.match_limit = static_cast<std::uint32_t>(config.match_limit);
    if (config.match_limit < 0) rules.match_limit = 0;
    if (config.map_time_limit_s > 0)
        rules.map_time_limit_s = static_cast<std::uint32_t>(config.map_time_limit_s);
    if (config.map_time_limit_s < 0) rules.map_time_limit_s = 0;
    if (config.time_limit_s > 0)
        rules.time_limit_s = static_cast<std::uint32_t>(config.time_limit_s);
    if (config.warmup_s > 0) rules.warmup_s = static_cast<std::uint32_t>(config.warmup_s);
    if (config.intermission_s > 0)
        rules.intermission_s = static_cast<std::uint32_t>(config.intermission_s);
    if (config.friendly_fire) rules.friendly_fire = true;
    std::array<int, 3> const suit_caps{config.suit_cap_light, config.suit_cap_medium,
                                       config.suit_cap_heavy};
    for (std::size_t s = 0; s < suit_caps.size(); ++s) {
        if (suit_caps[s] >= 0) rules.suit_cap_thirds[s] = static_cast<std::uint8_t>(suit_caps[s]);
    }
    if (config.flag_return_s > 0)
        rules.flag_return_s = static_cast<std::uint32_t>(config.flag_return_s);
    if (kind == ModeKind::k_ctf) rules.overtime_min = config.ctf_overtime_min;
    rules.flag_kill_holder = static_cast<std::uint32_t>(config.flag_kill_holder);
    rules.flag_kill_others = static_cast<std::uint32_t>(config.flag_kill_others);
    rules.flag_hold_score = static_cast<std::uint32_t>(config.flag_hold_score);
    // bots/bot_team are plumbed straight from GameConfig to spawnBots at the
    // app layer -- not a mode option, since bot_team's resolution NEEDS
    // team_count from the rules this function just built.
    return rules;
}

std::optional<std::string> flagHoldScoreWarning(GameConfig const& config) {
    if (config.game_mode == "tdm" && config.flag_hold_score > 0)
        return "flag_hold_score is ignored in tdm (it scores in ffa only)";
    return std::nullopt;
}

std::string_view configSectionName(ConfigSection section) {
    switch (section) {
        case ConfigSection::k_player:
            return "player";
        case ConfigSection::k_game:
            return "game";
        case ConfigSection::k_graphics:
            return "graphics";
        case ConfigSection::k_sound:
            return "sound";
        case ConfigSection::k_hud:
            return "hud";
        case ConfigSection::k_input:
            return "input";
        case ConfigSection::k_loadouts:
            return "loadouts";
        case ConfigSection::k_recording:
            return "recording";
        case ConfigSection::k_server:
            return "server";
    }
    return "";
}

std::optional<ConfigSection> configSectionFromName(std::string_view name) {
    for (ConfigSection const section : allConfigSections()) {
        if (configSectionName(section) == name) return section;
    }
    return std::nullopt;
}

std::vector<ConfigSection> const& allConfigSections() {
    static std::vector<ConfigSection> const k_sections = {
        ConfigSection::k_player,   ConfigSection::k_game,      ConfigSection::k_graphics,
        ConfigSection::k_sound,    ConfigSection::k_hud,       ConfigSection::k_input,
        ConfigSection::k_loadouts, ConfigSection::k_recording, ConfigSection::k_server,
    };
    return k_sections;
}

std::string generatePlayerUid() {
    std::random_device rd;
    std::mt19937_64 rng(static_cast<std::uint64_t>(rd()) << 32 ^ rd());
    std::uint64_t const value = rng();
    char buf[17];
    std::snprintf(buf, sizeof(buf), "%016llx", static_cast<unsigned long long>(value));
    return std::string(buf);
}

namespace {

std::string trim(std::string const& s) {
    std::size_t begin = 0;
    std::size_t end = s.size();
    while (begin < end && std::isspace(static_cast<unsigned char>(s[begin])) != 0) ++begin;
    while (end > begin && std::isspace(static_cast<unsigned char>(s[end - 1])) != 0) --end;
    return s.substr(begin, end - begin);
}

void warn(std::vector<std::string>* warnings, std::string message) {
    if (warnings != nullptr) warnings->push_back(std::move(message));
}

bool parseInt(std::string const& value, int min, int max, int* out) {
    try {
        std::size_t consumed = 0;
        int const parsed = std::stoi(value, &consumed);
        if (consumed != value.size() || parsed < min || parsed > max) return false;
        *out = parsed;
        return true;
    } catch (...) {
        return false;
    }
}

bool parseBool(std::string const& value, bool* out) {
    if (value == "true") {
        *out = true;
        return true;
    }
    if (value == "false") {
        *out = false;
        return true;
    }
    return false;
}

bool parseDouble(std::string const& value, double min, double max, double* out) {
    try {
        std::size_t consumed = 0;
        double const parsed = std::stod(value, &consumed);
        if (consumed != value.size() || !std::isfinite(parsed) || parsed < min || parsed > max) {
            return false;
        }
        *out = parsed;
        return true;
    } catch (...) {
        return false;
    }
}

// "#RRGGBB" -> three 0-255 channels.
bool parseColor(std::string const& value, int* r, int* g, int* b) {
    if (value.size() != 7 || value[0] != '#') return false;
    int channels[3];
    for (int c = 0; c < 3; ++c) {
        int v = 0;
        for (int i = 0; i < 2; ++i) {
            char const ch = value[1 + c * 2 + i];
            int digit = 0;
            if (ch >= '0' && ch <= '9') {
                digit = ch - '0';
            } else if (ch >= 'a' && ch <= 'f') {
                digit = 10 + (ch - 'a');
            } else if (ch >= 'A' && ch <= 'F') {
                digit = 10 + (ch - 'A');
            } else {
                return false;
            }
            v = v * 16 + digit;
        }
        channels[c] = v;
    }
    *r = channels[0];
    *g = channels[1];
    *b = channels[2];
    return true;
}

std::string colorToText(int r, int g, int b) {
    char buf[8];
    std::snprintf(buf, sizeof(buf), "#%02X%02X%02X", r, g, b);
    return buf;
}

// "Name" or "Name, Name" (scancode names may contain spaces, hence commas).
GameConfig::Binding parseBinding(std::string const& value) {
    GameConfig::Binding binding;
    std::size_t const comma = value.find(',');
    if (comma == std::string::npos) {
        binding.primary = trim(value);
    } else {
        binding.primary = trim(value.substr(0, comma));
        binding.secondary = trim(value.substr(comma + 1));
    }
    return binding;
}

std::string bindingToText(GameConfig::Binding const& binding) {
    if (binding.secondary.empty()) return binding.primary;
    return binding.primary + ", " + binding.secondary;
}

// Applies one `key = value` line to the field it names. Returns false on a
// malformed value (the caller keeps the pre-existing default).
bool applyField(FieldSpec const& spec, std::string const& value, GameConfig* config) {
    return std::visit(
        [&](auto const& field) -> bool {
            using Field = std::decay_t<decltype(field)>;
            if constexpr (std::is_same_v<Field, IntField>) {
                return parseInt(value, field.min, field.max, &(config->*field.member));
            } else if constexpr (std::is_same_v<Field, BoolField>) {
                return parseBool(value, &(config->*field.member));
            } else if constexpr (std::is_same_v<Field, DoubleField>) {
                return parseDouble(value, field.min, field.max, &(config->*field.member));
            } else if constexpr (std::is_same_v<Field, StringField>) {
                config->*field.member = value;
                return true;
            } else if constexpr (std::is_same_v<Field, EnumField>) {
                for (std::string_view choice : field.choices) {
                    if (value == choice) {
                        config->*field.member = value;
                        return true;
                    }
                }
                for (std::string_view token : field.unlisted) {
                    if (value == token) {
                        config->*field.member = value;
                        return true;
                    }
                }
                return false;
            } else if constexpr (std::is_same_v<Field, ColorField>) {
                return parseColor(value, &(config->*field.r), &(config->*field.g),
                                  &(config->*field.b));
            } else {  // BindingField
                config->*field.member = parseBinding(value);
                return true;
            }
        },
        spec);
}

// The warning for a value applyField refused: the key and the value, and for a bounded number
// field its allowed range "[min, max]".
std::string badValueNote(FieldSpec const& spec, std::string const& key, std::string const& value) {
    std::ostringstream range;
    if (auto const* int_field = std::get_if<IntField>(&spec)) {
        range << ", allowed [" << int_field->min << ", " << int_field->max << "]";
    } else if (auto const* double_field = std::get_if<DoubleField>(&spec)) {
        range << ", allowed [" << double_field->min << ", " << double_field->max << "]";
    }
    return "config: bad value for '" + key + "' ('" + value + "'" + range.str() +
           ") -- keeping the default";
}

std::string formatField(FieldSpec const& spec, GameConfig const& config) {
    return std::visit(
        [&](auto const& field) -> std::string {
            using Field = std::decay_t<decltype(field)>;
            if constexpr (std::is_same_v<Field, IntField>) {
                return std::to_string(config.*field.member);
            } else if constexpr (std::is_same_v<Field, BoolField>) {
                return (config.*field.member) ? "true" : "false";
            } else if constexpr (std::is_same_v<Field, DoubleField>) {
                std::ostringstream out;
                out << config.*field.member;
                return out.str();
            } else if constexpr (std::is_same_v<Field, StringField>) {
                return config.*field.member;
            } else if constexpr (std::is_same_v<Field, EnumField>) {
                return config.*field.member;
            } else if constexpr (std::is_same_v<Field, ColorField>) {
                return colorToText(config.*field.r, config.*field.g, config.*field.b);
            } else {  // BindingField
                return bindingToText(config.*field.member);
            }
        },
        spec);
}

char const* sectionComment(ConfigSection section) {
    switch (section) {
        case ConfigSection::k_graphics:
            return "-- Graphics --";
        case ConfigSection::k_player:
            return "-- Player identity --";
        case ConfigSection::k_server:
            return "-- Server --";
        case ConfigSection::k_input:
            return "-- Input (key bindings, mouse) --";
        case ConfigSection::k_hud:
            return "-- HUD --";
        case ConfigSection::k_loadouts:
            return "-- Loadouts --";
        case ConfigSection::k_game:
            return "-- Game --";
        case ConfigSection::k_sound:
            return "-- Sound --";
        case ConfigSection::k_recording:
            return "-- Recording --";
    }
    return "";
}

char const* kindName(FieldSpec const& spec) {
    return std::visit(
        [](auto const& field) -> char const* {
            using Field = std::decay_t<decltype(field)>;
            if constexpr (std::is_same_v<Field, IntField>) {
                return "int";
            } else if constexpr (std::is_same_v<Field, BoolField>) {
                return "bool";
            } else if constexpr (std::is_same_v<Field, DoubleField>) {
                return "double";
            } else if constexpr (std::is_same_v<Field, StringField>) {
                return "string";
            } else if constexpr (std::is_same_v<Field, EnumField>) {
                return "enum";
            } else if constexpr (std::is_same_v<Field, ColorField>) {
                return "color";
            } else {  // BindingField
                return "keybind";
            }
        },
        spec);
}

std::string jsonString(std::string const& s) {
    std::string out = "\"";
    for (char c : s) {
        switch (c) {
            case '"':
                out += "\\\"";
                break;
            case '\\':
                out += "\\\\";
                break;
            case '\n':
                out += "\\n";
                break;
            default:
                out += c;
        }
    }
    out += "\"";
    return out;
}

std::string fieldSchemaJson(FieldDescriptor const& field, GameConfig const& defaults) {
    std::ostringstream out;
    out << "{\"key\":" << jsonString(std::string(field.key))
        << ",\"section\":" << jsonString(std::string(configSectionName(field.section)))
        << ",\"kind\":" << jsonString(kindName(field.spec));
    std::visit(
        [&](auto const& spec) {
            using Field = std::decay_t<decltype(spec)>;
            if constexpr (std::is_same_v<Field, IntField>) {
                out << ",\"min\":" << spec.min << ",\"max\":" << spec.max
                    << ",\"default\":" << (defaults.*spec.member);
            } else if constexpr (std::is_same_v<Field, BoolField>) {
                out << ",\"default\":" << ((defaults.*spec.member) ? "true" : "false");
            } else if constexpr (std::is_same_v<Field, DoubleField>) {
                out << ",\"min\":" << spec.min << ",\"max\":" << spec.max
                    << ",\"default\":" << (defaults.*spec.member);
            } else if constexpr (std::is_same_v<Field, StringField>) {
                out << ",\"default\":" << jsonString(defaults.*spec.member);
            } else if constexpr (std::is_same_v<Field, EnumField>) {
                out << ",\"choices\":[";
                for (std::size_t i = 0; i < spec.choices.size(); ++i) {
                    if (i != 0) out << ",";
                    out << jsonString(std::string(spec.choices[i]));
                }
                out << "]";
                if (!spec.unlisted.empty()) {
                    out << ",\"unlisted\":[";
                    for (std::size_t i = 0; i < spec.unlisted.size(); ++i) {
                        if (i != 0) out << ",";
                        out << jsonString(std::string(spec.unlisted[i]));
                    }
                    out << "]";
                }
                out << ",\"default\":" << jsonString(defaults.*spec.member);
            } else if constexpr (std::is_same_v<Field, ColorField>) {
                out << ",\"default\":"
                    << jsonString(
                           colorToText(defaults.*spec.r, defaults.*spec.g, defaults.*spec.b));
            } else {  // BindingField
                out << ",\"default\":" << jsonString(bindingToText(defaults.*spec.member));
            }
        },
        field.spec);
    if (field.hidden) out << ",\"hidden\":true";
    if (field.advanced) out << ",\"advanced\":true";
    std::string modes;
    bool restricted = false;
    for (ModeKind const kind : k_all_mode_kinds) {
        if (!fieldAppliesToMode(field.key, kind)) {
            restricted = true;
            continue;
        }
        if (!modes.empty()) modes += ",";
        modes += jsonString(std::string(modeName(kind)));
    }
    if (restricted) out << ",\"modes\":[" << modes << "]";
    if (!field.help.empty()) out << ",\"help\":" << jsonString(std::string(field.help));
    out << "}";
    return out.str();
}

}  // namespace

GameConfig parseGameConfig(std::string const& text, std::vector<std::string>* warnings) {
    GameConfig config;
    std::istringstream stream(text);
    std::string line;
    int line_number = 0;
    while (std::getline(stream, line)) {
        ++line_number;
        std::string const stripped = trim(line);
        if (stripped.empty() || stripped[0] == '#') continue;
        std::size_t const eq = stripped.find('=');
        if (eq == std::string::npos) {
            warn(warnings, "config line " + std::to_string(line_number) + ": no '=' -- ignored");
            continue;
        }
        std::string const key = trim(stripped.substr(0, eq));
        std::string const value = trim(stripped.substr(eq + 1));

        FieldDescriptor const* field = nullptr;
        for (FieldDescriptor const& candidate : fieldDescriptors()) {
            if (candidate.key == key) {
                field = &candidate;
                break;
            }
        }
        if (field == nullptr) {
            warn(warnings, "config: unknown key '" + key + "' -- ignored");
            continue;
        }
        if (!applyField(field->spec, value, &config)) {
            warn(warnings, badValueNote(field->spec, key, value));
        }
    }
    return config;
}

std::string serializeGameConfig(GameConfig const& config) {
    std::ostringstream out;
    out << "# unbound configuration -- edited by hand or (later) via the browser config UI.\n"
        << "# Key bindings are SDL scancode names; two per action, comma-separated.\n";
    ConfigSection current_section = ConfigSection::k_graphics;
    bool first = true;
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (first || field.section != current_section) {
            current_section = field.section;
            first = false;
            out << "\n# " << sectionComment(current_section) << "\n";
        }
        out << field.key << " = " << formatField(field.spec, config) << "\n";
    }
    return out.str();
}

std::string configSchemaJson() {
    GameConfig const defaults;
    std::ostringstream out;
    out << "{\"fields\":[";
    bool first = true;
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (!first) out << ",";
        first = false;
        out << fieldSchemaJson(field, defaults);
    }
    out << "]}";
    return out.str();
}

GameConfig loadGameConfig(std::string const& path, std::vector<std::string>* warnings) {
    std::ifstream file(path);
    if (!file) {
        warn(warnings, "config: '" + path + "' not found -- using defaults");
        return GameConfig{};
    }
    std::ostringstream contents;
    contents << file.rdbuf();
    return parseGameConfig(contents.str(), warnings);
}

std::uint64_t parsePlayerUid(std::string const& hex) {
    if (hex.empty() || hex.size() > 16) return 0;
    std::uint64_t value = 0;
    for (char c : hex) {
        int digit;
        if (c >= '0' && c <= '9')
            digit = c - '0';
        else if (c >= 'a' && c <= 'f')
            digit = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F')
            digit = c - 'A' + 10;
        else
            return 0;  // not hex -- treat the whole value as absent
        value = (value << 4) | static_cast<std::uint64_t>(digit);
    }
    return value;
}

DomainParseResult parseGameConfigDomain(ConfigSection section, std::string const& text,
                                        GameConfig const& base) {
    DomainParseResult result;
    result.config = base;
    // A key resolved through canonicalLoadoutKey is
    // applied only AFTER every exact-key line in the file has landed (below), and only for a
    // canonical key no exact-key line already set -- so the new key wins regardless of which
    // line comes first. Held as (canonical key, value, original key -- for the warning text) in
    // file order; a repeated alias for the same position still resolves last-one-wins among
    // themselves, same as an ordinary repeated key would.
    std::vector<std::array<std::string, 3>> pending_aliases;
    std::set<std::string> exactly_set_keys;

    std::istringstream stream(text);
    std::string line;
    int line_number = 0;
    while (std::getline(stream, line)) {
        ++line_number;
        std::string const stripped = trim(line);
        if (stripped.empty() || stripped[0] == '#') continue;
        std::size_t const eq = stripped.find('=');
        if (eq == std::string::npos) {
            result.warnings.push_back("config line " + std::to_string(line_number) +
                                      ": no '=' -- ignored");
            continue;
        }
        std::string const key = trim(stripped.substr(0, eq));
        std::string const value = trim(stripped.substr(eq + 1));

        FieldDescriptor const* field = nullptr;
        for (FieldDescriptor const& candidate : fieldDescriptors()) {
            if (candidate.key == key) {
                field = &candidate;
                break;
            }
        }
        if (field != nullptr) {
            if (field->section != section) {
                result.errors.push_back("config: '" + key + "' belongs to the '" +
                                        std::string(configSectionName(field->section)) +
                                        "' domain, not '" +
                                        std::string(configSectionName(section)) + "' -- rejected");
                continue;
            }
            if (!applyField(field->spec, value, &result.config)) {
                result.warnings.push_back(badValueNote(field->spec, key, value));
            }
            exactly_set_keys.insert(key);
            continue;
        }
        std::string_view const canonical = canonicalLoadoutKey(key);
        if (!canonical.empty()) {
            pending_aliases.push_back({std::string(canonical), value, key});
            continue;
        }
        result.warnings.push_back("config: unknown key '" + key + "' -- ignored");
    }

    for (auto const& [canonical_key, value, original_key] : pending_aliases) {
        if (exactly_set_keys.count(canonical_key) != 0) continue;  // the new key already won
        FieldDescriptor const* field = nullptr;
        for (FieldDescriptor const& candidate : fieldDescriptors()) {
            if (candidate.key == canonical_key) {
                field = &candidate;
                break;
            }
        }
        if (field == nullptr) continue;  // canonicalLoadoutKey only ever names a real descriptor
        if (field->section != section) {
            result.errors.push_back("config: '" + original_key + "' belongs to the '" +
                                    std::string(configSectionName(field->section)) +
                                    "' domain, not '" + std::string(configSectionName(section)) +
                                    "' -- rejected");
            continue;
        }
        if (!applyField(field->spec, value, &result.config)) {
            result.warnings.push_back(badValueNote(field->spec, original_key, value));
        }
    }
    return result;
}

std::string serializeGameConfigDomain(ConfigSection section, GameConfig const& config) {
    std::ostringstream out;
    out << "# unbound " << configSectionName(section)
        << " configuration -- edited by hand or via the browser config UI.\n";
    if (section == ConfigSection::k_input) {
        out << "# Key bindings are SDL scancode names; two per action, comma-separated.\n";
    }
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.section != section) continue;
        out << field.key << " = " << formatField(field.spec, config) << "\n";
    }
    return out.str();
}

bool isValidConfigName(std::string const& name) {
    if (name.empty() || name.size() > 32) return false;
    auto const is_az09 = [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'); };
    if (!is_az09(name[0])) return false;
    for (std::size_t i = 1; i < name.size(); ++i) {
        char const c = name[i];
        if (!is_az09(c) && c != '_' && c != '-') return false;
    }
    return true;
}

std::string domainFileName(std::string const& name, ConfigSection domain) {
    return name + "." + std::string(configSectionName(domain)) + ".cfg";
}

std::vector<std::string> discoverConfigNames(std::string const& dir, ConfigSection domain) {
    std::set<std::string> names;
    names.insert("default");
    std::string const suffix = "." + std::string(configSectionName(domain)) + ".cfg";
    std::error_code ec;
    if (std::filesystem::exists(dir, ec) && !ec) {
        for (auto const& entry : std::filesystem::directory_iterator(dir, ec)) {
            if (ec || !entry.is_regular_file()) continue;
            std::string const filename = entry.path().filename().string();
            if (filename.size() <= suffix.size()) continue;
            if (filename.compare(filename.size() - suffix.size(), suffix.size(), suffix) != 0) {
                continue;
            }
            std::string const name = filename.substr(0, filename.size() - suffix.size());
            if (isValidConfigName(name)) names.insert(name);
        }
    }
    return std::vector<std::string>(names.begin(), names.end());
}

std::string crosshairFileName(std::string const& name) { return name + ".crosshair.cfg"; }

std::vector<std::string> discoverCrosshairNames(std::string const& dir) {
    std::set<std::string> names;
    names.insert("default");
    std::string const suffix = ".crosshair.cfg";
    std::error_code ec;
    if (std::filesystem::exists(dir, ec) && !ec) {
        for (auto const& entry : std::filesystem::directory_iterator(dir, ec)) {
            if (ec || !entry.is_regular_file()) continue;
            std::string const filename = entry.path().filename().string();
            if (filename.size() <= suffix.size()) continue;
            if (filename.compare(filename.size() - suffix.size(), suffix.size(), suffix) != 0) {
                continue;
            }
            std::string const name = filename.substr(0, filename.size() - suffix.size());
            if (isValidConfigName(name)) names.insert(name);
        }
    }
    return std::vector<std::string>(names.begin(), names.end());
}

std::string_view tutorialLoadoutsFileText() {
    static std::string const k_text =
        "# unbound newcomer loadouts -- a fresh player set starts with these; edited by hand or "
        "via the browser config UI.\n"
        "loadout_1_name = Light\n"
        "loadout_1_suit = light\n"
        "loadout_1_melee = sword\n"
        "loadout_1_weapon_1 = revolver\n"
        "loadout_1_weapon_2 = disc_launcher_s\n"
        "loadout_1_weapon_3 = none\n"
        "loadout_1_weapon_4 = none\n"
        "loadout_1_grenade_chassis = bouncy\n"
        "loadout_1_grenade_payload = explosive\n"
        "loadout_1_arm_item = grenade\n"
        "loadout_1_arm_weapon = none\n"
        "loadout_2_name = Medium\n"
        "loadout_2_suit = medium\n"
        "loadout_2_melee = sword\n"
        "loadout_2_weapon_1 = revolver\n"
        "loadout_2_weapon_2 = chaingun_s\n"
        "loadout_2_weapon_3 = disc_launcher_m\n"
        "loadout_2_weapon_4 = none\n"
        "loadout_2_grenade_chassis = bouncy\n"
        "loadout_2_grenade_payload = explosive\n"
        "loadout_2_arm_item = grenade\n"
        "loadout_2_arm_weapon = none\n"
        "loadout_3_name = Heavy\n"
        "loadout_3_suit = heavy\n"
        "loadout_3_melee = sword\n"
        "loadout_3_weapon_1 = shotgun\n"
        "loadout_3_weapon_2 = chaingun_s\n"
        "loadout_3_weapon_3 = disc_launcher_m\n"
        "loadout_3_weapon_4 = mortar\n"
        "loadout_3_grenade_chassis = bouncy\n"
        "loadout_3_grenade_payload = explosive\n"
        "loadout_3_arm_item = grenade\n"
        "loadout_3_arm_weapon = none\n"
        "loadout_4_name = Loadout4\n"
        "loadout_4_suit = light\n"
        "loadout_4_melee = sword\n"
        "loadout_4_weapon_1 = revolver\n"
        "loadout_4_weapon_2 = disc_launcher_s\n"
        "loadout_4_weapon_3 = none\n"
        "loadout_4_weapon_4 = none\n"
        "loadout_4_grenade_chassis = bouncy\n"
        "loadout_4_grenade_payload = explosive\n"
        "loadout_4_arm_item = grenade\n"
        "loadout_4_arm_weapon = none\n"
        "loadout_5_name = Loadout5\n"
        "loadout_5_suit = medium\n"
        "loadout_5_melee = sword\n"
        "loadout_5_weapon_1 = revolver\n"
        "loadout_5_weapon_2 = chaingun_s\n"
        "loadout_5_weapon_3 = disc_launcher_m\n"
        "loadout_5_weapon_4 = none\n"
        "loadout_5_grenade_chassis = bouncy\n"
        "loadout_5_grenade_payload = explosive\n"
        "loadout_5_arm_item = grenade\n"
        "loadout_5_arm_weapon = none\n"
        "loadout_6_name = Loadout6\n"
        "loadout_6_suit = heavy\n"
        "loadout_6_melee = sword\n"
        "loadout_6_weapon_1 = shotgun\n"
        "loadout_6_weapon_2 = chaingun_s\n"
        "loadout_6_weapon_3 = disc_launcher_m\n"
        "loadout_6_weapon_4 = mortar\n"
        "loadout_6_grenade_chassis = bouncy\n"
        "loadout_6_grenade_payload = explosive\n"
        "loadout_6_arm_item = grenade\n"
        "loadout_6_arm_weapon = none\n"
        "loadout_7_name = Loadout7\n"
        "loadout_7_suit = light\n"
        "loadout_7_melee = sword\n"
        "loadout_7_weapon_1 = revolver\n"
        "loadout_7_weapon_2 = disc_launcher_s\n"
        "loadout_7_weapon_3 = none\n"
        "loadout_7_weapon_4 = none\n"
        "loadout_7_grenade_chassis = bouncy\n"
        "loadout_7_grenade_payload = explosive\n"
        "loadout_7_arm_item = grenade\n"
        "loadout_7_arm_weapon = none\n"
        "loadout_8_name = Loadout8\n"
        "loadout_8_suit = medium\n"
        "loadout_8_melee = sword\n"
        "loadout_8_weapon_1 = revolver\n"
        "loadout_8_weapon_2 = chaingun_s\n"
        "loadout_8_weapon_3 = disc_launcher_m\n"
        "loadout_8_weapon_4 = none\n"
        "loadout_8_grenade_chassis = bouncy\n"
        "loadout_8_grenade_payload = explosive\n"
        "loadout_8_arm_item = grenade\n"
        "loadout_8_arm_weapon = none\n"
        "loadout_9_name = Loadout9\n"
        "loadout_9_suit = heavy\n"
        "loadout_9_melee = sword\n"
        "loadout_9_weapon_1 = shotgun\n"
        "loadout_9_weapon_2 = chaingun_s\n"
        "loadout_9_weapon_3 = disc_launcher_m\n"
        "loadout_9_weapon_4 = mortar\n"
        "loadout_9_grenade_chassis = bouncy\n"
        "loadout_9_grenade_payload = explosive\n"
        "loadout_9_arm_item = grenade\n"
        "loadout_9_arm_weapon = none\n";
    return k_text;
}

std::string_view defaultCrosshairFileText() {
    static std::string const k_text =
        "# unbound crosshair file -- one hud element line per line; group= picks the weapon: "
        "default | kind:<projectile> | family:<weapon family> | weapon:<weapon>\n"
        "# example: see the kind:disc and kind:grenade groups below\n"
        "type=line name=left group=default anchor=center offset=0,0 "
        "color=#EBEBEBDC from=-11,0 to=-3,0 thickness=1.5\n"
        "type=line name=right group=default anchor=center offset=0,0 "
        "color=#EBEBEBDC from=3,0 to=11,0 thickness=1.5\n"
        "type=line name=top group=default anchor=center offset=0,0 "
        "color=#EBEBEBDC from=0,-11 to=0,-3 thickness=1.5\n"
        "type=line name=bottom group=default anchor=center offset=0,0 "
        "color=#EBEBEBDC from=0,3 to=0,11 thickness=1.5\n"
        "# discs: the four corners of a horizontal box\n"
        "type=line name=disc_top_left_h group=kind:disc anchor=center offset=0,0 "
        "color=#EBEBEBDC from=-12,-7 to=-7,-7 thickness=1.5\n"
        "type=line name=disc_top_left_v group=kind:disc anchor=center offset=0,0 "
        "color=#EBEBEBDC from=-12,-7 to=-12,-2 thickness=1.5\n"
        "type=line name=disc_top_right_h group=kind:disc anchor=center offset=0,0 "
        "color=#EBEBEBDC from=12,-7 to=7,-7 thickness=1.5\n"
        "type=line name=disc_top_right_v group=kind:disc anchor=center offset=0,0 "
        "color=#EBEBEBDC from=12,-7 to=12,-2 thickness=1.5\n"
        "type=line name=disc_bottom_left_h group=kind:disc anchor=center offset=0,0 "
        "color=#EBEBEBDC from=-12,7 to=-7,7 thickness=1.5\n"
        "type=line name=disc_bottom_left_v group=kind:disc anchor=center offset=0,0 "
        "color=#EBEBEBDC from=-12,7 to=-12,2 thickness=1.5\n"
        "type=line name=disc_bottom_right_h group=kind:disc anchor=center offset=0,0 "
        "color=#EBEBEBDC from=12,7 to=7,7 thickness=1.5\n"
        "type=line name=disc_bottom_right_v group=kind:disc anchor=center offset=0,0 "
        "color=#EBEBEBDC from=12,7 to=12,2 thickness=1.5\n"
        "# shuriken launchers: the disc box with a 2x2 px dot on the aim point\n"
        "type=line name=shuriken_top_left_h group=family:shuriken_launcher anchor=center "
        "offset=0,0 "
        "color=#EBEBEBDC from=-12,-7 to=-7,-7 thickness=1.5\n"
        "type=line name=shuriken_top_left_v group=family:shuriken_launcher anchor=center "
        "offset=0,0 "
        "color=#EBEBEBDC from=-12,-7 to=-12,-2 thickness=1.5\n"
        "type=line name=shuriken_top_right_h group=family:shuriken_launcher anchor=center "
        "offset=0,0 "
        "color=#EBEBEBDC from=12,-7 to=7,-7 thickness=1.5\n"
        "type=line name=shuriken_top_right_v group=family:shuriken_launcher anchor=center "
        "offset=0,0 "
        "color=#EBEBEBDC from=12,-7 to=12,-2 thickness=1.5\n"
        "type=line name=shuriken_bottom_left_h group=family:shuriken_launcher anchor=center "
        "offset=0,0 "
        "color=#EBEBEBDC from=-12,7 to=-7,7 thickness=1.5\n"
        "type=line name=shuriken_bottom_left_v group=family:shuriken_launcher anchor=center "
        "offset=0,0 "
        "color=#EBEBEBDC from=-12,7 to=-12,2 thickness=1.5\n"
        "type=line name=shuriken_bottom_right_h group=family:shuriken_launcher anchor=center "
        "offset=0,0 "
        "color=#EBEBEBDC from=12,7 to=7,7 thickness=1.5\n"
        "type=line name=shuriken_bottom_right_v group=family:shuriken_launcher anchor=center "
        "offset=0,0 "
        "color=#EBEBEBDC from=12,7 to=12,2 thickness=1.5\n"
        "type=line name=shuriken_dot group=family:shuriken_launcher anchor=center offset=0,0 "
        "color=#EBEBEBDC from=-1.5,-0.5 to=0.5,-0.5 thickness=2\n"
        "# bolts (imploder): the four corners of a vertical box\n"
        "type=line name=bolt_top_left_h group=kind:bolt anchor=center offset=0,0 "
        "color=#EBEBEBDC from=-7,-12 to=-2,-12 thickness=1.5\n"
        "type=line name=bolt_top_left_v group=kind:bolt anchor=center offset=0,0 "
        "color=#EBEBEBDC from=-7,-12 to=-7,-7 thickness=1.5\n"
        "type=line name=bolt_top_right_h group=kind:bolt anchor=center offset=0,0 "
        "color=#EBEBEBDC from=7,-12 to=2,-12 thickness=1.5\n"
        "type=line name=bolt_top_right_v group=kind:bolt anchor=center offset=0,0 "
        "color=#EBEBEBDC from=7,-12 to=7,-7 thickness=1.5\n"
        "type=line name=bolt_bottom_left_h group=kind:bolt anchor=center offset=0,0 "
        "color=#EBEBEBDC from=-7,12 to=-2,12 thickness=1.5\n"
        "type=line name=bolt_bottom_left_v group=kind:bolt anchor=center offset=0,0 "
        "color=#EBEBEBDC from=-7,12 to=-7,7 thickness=1.5\n"
        "type=line name=bolt_bottom_right_h group=kind:bolt anchor=center offset=0,0 "
        "color=#EBEBEBDC from=7,12 to=2,12 thickness=1.5\n"
        "type=line name=bolt_bottom_right_v group=kind:bolt anchor=center offset=0,0 "
        "color=#EBEBEBDC from=7,12 to=7,7 thickness=1.5\n"
        "# impalers: the vertical box with a vertical centre line\n"
        "type=line name=impaler_top_left_h group=family:impaler anchor=center offset=0,0 "
        "color=#EBEBEBDC from=-7,-12 to=-2,-12 thickness=1.5\n"
        "type=line name=impaler_top_left_v group=family:impaler anchor=center offset=0,0 "
        "color=#EBEBEBDC from=-7,-12 to=-7,-7 thickness=1.5\n"
        "type=line name=impaler_top_right_h group=family:impaler anchor=center offset=0,0 "
        "color=#EBEBEBDC from=7,-12 to=2,-12 thickness=1.5\n"
        "type=line name=impaler_top_right_v group=family:impaler anchor=center offset=0,0 "
        "color=#EBEBEBDC from=7,-12 to=7,-7 thickness=1.5\n"
        "type=line name=impaler_bottom_left_h group=family:impaler anchor=center offset=0,0 "
        "color=#EBEBEBDC from=-7,12 to=-2,12 thickness=1.5\n"
        "type=line name=impaler_bottom_left_v group=family:impaler anchor=center offset=0,0 "
        "color=#EBEBEBDC from=-7,12 to=-7,7 thickness=1.5\n"
        "type=line name=impaler_bottom_right_h group=family:impaler anchor=center offset=0,0 "
        "color=#EBEBEBDC from=7,12 to=2,12 thickness=1.5\n"
        "type=line name=impaler_bottom_right_v group=family:impaler anchor=center offset=0,0 "
        "color=#EBEBEBDC from=7,12 to=7,7 thickness=1.5\n"
        "type=line name=impaler_center group=family:impaler anchor=center offset=0,0 "
        "color=#EBEBEBDC from=0,-5 to=0,5 thickness=1.5\n"
        "# grenades: a long vertical line with range ticks\n"
        "type=line name=grenade_shaft group=kind:grenade anchor=center offset=0,0 "
        "color=#EBEBEBDC from=0,-4 to=0,28 thickness=1.5\n"
        "type=line name=grenade_tick_1 group=kind:grenade anchor=center offset=0,0 "
        "color=#EBEBEBDC from=-4,4 to=4,4 thickness=1.5\n"
        "type=line name=grenade_tick_2 group=kind:grenade anchor=center offset=0,0 "
        "color=#EBEBEBDC from=-4,10 to=4,10 thickness=1.5\n"
        "type=line name=grenade_tick_3 group=kind:grenade anchor=center offset=0,0 "
        "color=#EBEBEBDC from=-3,16 to=3,16 thickness=1.5\n"
        "type=line name=grenade_tick_4 group=kind:grenade anchor=center offset=0,0 "
        "color=#EBEBEBDC from=-3,22 to=3,22 thickness=1.5\n"
        "type=line name=grenade_tick_5 group=kind:grenade anchor=center offset=0,0 "
        "color=#EBEBEBDC from=-2,28 to=2,28 thickness=1.5\n"
        "# mortar shells: a longer, thicker range ladder\n"
        "type=line name=mortar_shaft group=kind:mortar anchor=center offset=0,0 "
        "color=#EBEBEBDC from=0,-6 to=0,46 thickness=2\n"
        "type=line name=mortar_tick_1 group=kind:mortar anchor=center offset=0,0 "
        "color=#EBEBEBDC from=-7,6 to=7,6 thickness=2\n"
        "type=line name=mortar_tick_2 group=kind:mortar anchor=center offset=0,0 "
        "color=#EBEBEBDC from=-6,14 to=6,14 thickness=2\n"
        "type=line name=mortar_tick_3 group=kind:mortar anchor=center offset=0,0 "
        "color=#EBEBEBDC from=-6,22 to=6,22 thickness=2\n"
        "type=line name=mortar_tick_4 group=kind:mortar anchor=center offset=0,0 "
        "color=#EBEBEBDC from=-5,30 to=5,30 thickness=2\n"
        "type=line name=mortar_tick_5 group=kind:mortar anchor=center offset=0,0 "
        "color=#EBEBEBDC from=-5,38 to=5,38 thickness=2\n"
        "type=line name=mortar_tick_6 group=kind:mortar anchor=center offset=0,0 "
        "color=#EBEBEBDC from=-4,46 to=4,46 thickness=2\n"
        "# railgun: a dot inside a ring\n"
        "type=circle name=rail_ring group=weapon:railgun anchor=center offset=0,0 "
        "color=#EBEBEBDC border=1.5 radius=11\n"
        "type=circle name=rail_dot group=weapon:railgun anchor=center offset=0,0 "
        "color=#EBEBEBDC border=2 radius=1\n";
    return k_text;
}

void writeActiveSelection(std::string const& dir,
                          std::map<ConfigSection, std::string> const& selection) {
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    std::ofstream file(dir + "/active.cfg", std::ios::trunc);
    for (ConfigSection const domain : allConfigSections()) {
        auto const it = selection.find(domain);
        std::string const name = it != selection.end() ? it->second : "default";
        file << configSectionName(domain) << " = " << name << "\n";
    }
}

bool writeActiveSelectionForName(std::string const& dir, std::string const& name) {
    if (!isValidConfigName(name)) return false;
    std::map<ConfigSection, std::string> selection;
    for (ConfigSection const domain : allConfigSections()) selection[domain] = name;
    writeActiveSelection(dir, selection);
    return true;
}

std::map<ConfigSection, std::string> readActiveSelection(std::string const& dir) {
    std::map<ConfigSection, std::string> selection;
    for (ConfigSection const domain : allConfigSections()) selection[domain] = "default";

    std::ifstream file(dir + "/active.cfg");
    if (!file) return selection;
    std::ostringstream contents;
    contents << file.rdbuf();
    std::istringstream stream(contents.str());
    std::string line;
    while (std::getline(stream, line)) {
        std::string const stripped = trim(line);
        if (stripped.empty() || stripped[0] == '#') continue;
        std::size_t const eq = stripped.find('=');
        if (eq == std::string::npos) continue;
        std::string const key = trim(stripped.substr(0, eq));
        std::string const value = trim(stripped.substr(eq + 1));
        std::optional<ConfigSection> const domain = configSectionFromName(key);
        if (domain.has_value() && !value.empty()) selection[*domain] = value;
    }
    return selection;
}

namespace {

// Writes the shipped files every new config dir holds besides its domain files:
// default.crosshair.cfg and tutorial.loadouts.cfg.
void seedShippedFiles(std::string const& dir) {
    std::ofstream crosshair_file(dir + "/" + crosshairFileName("default"), std::ios::trunc);
    crosshair_file << defaultCrosshairFileText();
    std::ofstream tutorial_file(
        dir + "/" +
            domainFileName(std::string(k_tutorial_loadouts_name), ConfigSection::k_loadouts),
        std::ios::trunc);
    tutorial_file << tutorialLoadoutsFileText();
}

}  // namespace

std::string ensureConfigDir(std::string const& dir, std::string const& legacy_cfg_path) {
    namespace fs = std::filesystem;
    std::error_code ec;
    if (fs::exists(dir, ec)) return {};  // already set up

    if (fs::exists(legacy_cfg_path, ec) && fs::is_regular_file(legacy_cfg_path, ec)) {
        GameConfig const legacy = loadGameConfig(legacy_cfg_path);
        fs::create_directories(dir, ec);
        for (ConfigSection const domain : allConfigSections()) {
            std::ofstream file(dir + "/" + domainFileName("migrated", domain), std::ios::trunc);
            file << serializeGameConfigDomain(domain, legacy);
        }
        std::map<ConfigSection, std::string> selection;
        for (ConfigSection const domain : allConfigSections()) selection[domain] = "migrated";
        writeActiveSelection(dir, selection);
        std::string const backup_path = legacy_cfg_path + ".migrated-backup";
        fs::rename(legacy_cfg_path, backup_path, ec);
        seedShippedFiles(dir);
        return "migrated legacy '" + legacy_cfg_path + "' into '" + dir + "' (backup: '" +
               backup_path + "')";
    }

    fs::create_directories(dir, ec);
    GameConfig const defaults;
    for (ConfigSection const domain : allConfigSections()) {
        std::ofstream file(dir + "/" + domainFileName("default", domain), std::ios::trunc);
        file << serializeGameConfigDomain(domain, defaults);
    }
    seedShippedFiles(dir);
    return "seeded default configs in '" + dir + "'";
}

GameConfig loadGameConfigFromDomains(std::string const& dir, std::vector<std::string>* warnings) {
    GameConfig config;
    std::map<ConfigSection, std::string> const selection = readActiveSelection(dir);
    // Where the k_player domain SHOULD persist -- its own name's file, even
    // when this load actually fell back to default.player.cfg (see
    // player_domain_is_fallback below), so a fresh uid always lands in the
    // named config's own file, never default's.
    std::string player_domain_path;
    // True when the player domain fell back to default.player.cfg instead of
    // its own named file: the player_uid just loaded (if any) is then
    // DEFAULT's, not this name's own, so it must not be kept as-is -- see the
    // fresh-mint block below.
    bool player_domain_is_fallback = false;
    bool player_domain_is_protected = false;

    for (ConfigSection const domain : allConfigSections()) {
        std::string name = selection.at(domain);
        std::string const domain_name = std::string(configSectionName(domain));
        if (!isValidConfigName(name)) {
            warn(warnings, "config: invalid name '" + name + "' for domain '" + domain_name +
                               "' -- using default");
            name = "default";
        }
        std::string const path = dir + "/" + domainFileName(name, domain);
        if (domain == ConfigSection::k_player) {
            player_domain_path = path;
            player_domain_is_protected = isProtectedConfigName(name);
        }

        // A named file that doesn't exist (a stale/hand-edited active.cfg
        // selection) falls back to default.<domain>.cfg before giving up on
        // schema defaults -- one consistent rule for every domain.
        std::ifstream file(path);
        std::string used_path = path;
        if (!file && name != "default") {
            used_path = dir + "/" + domainFileName("default", domain);
            file.open(used_path);
            if (file) {
                warn(warnings, "config: '" + path + "' not found -- falling back to '" + used_path +
                                   "' for '" + domain_name + "'");
                if (domain == ConfigSection::k_player) player_domain_is_fallback = true;
            }
        }
        if (!file) {
            warn(warnings, "config: '" + used_path + "' not found -- using schema defaults for '" +
                               domain_name + "'");
            continue;
        }
        std::ostringstream contents;
        contents << file.rdbuf();
        DomainParseResult result = parseGameConfigDomain(domain, contents.str(), config);
        for (std::string& w : result.warnings) warn(warnings, std::move(w));
        for (std::string& e : result.errors) warn(warnings, std::move(e));
        config = std::move(result.config);
        if (domain == ConfigSection::k_server) {
            if (std::optional<std::string> line = flagHoldScoreWarning(config))
                warn(warnings, std::move(*line));
        }
    }

    // A uid missing from the player file, or inherited through the default
    // fallback (which would share one identity between configs), is replaced
    // by a fresh one and persisted into the named player file so identity is
    // stable from the next join onward. The protected default player file is
    // never written: with "default" selected the uid lives in memory for this
    // run only. An unwritable path also leaves it in memory -- never fatal.
    if (config.player_uid.empty() || player_domain_is_fallback) {
        config.player_uid = generatePlayerUid();
        if (!player_domain_path.empty() && !player_domain_is_protected) {
            std::error_code ec;
            std::filesystem::create_directories(dir, ec);
            std::ofstream out(player_domain_path, std::ios::trunc);
            if (out) out << serializeGameConfigDomain(ConfigSection::k_player, config);
        }
    }
    return config;
}

std::optional<std::string> readConfigDomainFile(std::string const& dir, std::string const& name,
                                                ConfigSection domain) {
    std::ifstream file(dir + "/" + domainFileName(name, domain));
    if (!file) {
        if (name == k_tutorial_loadouts_name && domain == ConfigSection::k_loadouts) {
            return std::string(tutorialLoadoutsFileText());
        }
        return std::nullopt;
    }
    std::ostringstream contents;
    contents << file.rdbuf();
    return contents.str();
}

GameConfig loadGameConfigNamedSet(std::string const& dir, std::string const& name,
                                  std::vector<std::string>* warnings) {
    GameConfig config;
    for (ConfigSection const domain : allConfigSections()) {
        std::optional<std::string> const text = readConfigDomainFile(dir, name, domain);
        if (!text) {
            warn(warnings, "config: '" + dir + "/" + domainFileName(name, domain) +
                               "' not found -- using schema defaults for '" +
                               std::string(configSectionName(domain)) + "'");
            continue;
        }
        DomainParseResult result = parseGameConfigDomain(domain, *text, config);
        for (std::string& w : result.warnings) warn(warnings, std::move(w));
        for (std::string& e : result.errors) warn(warnings, std::move(e));
        config = std::move(result.config);
        if (domain == ConfigSection::k_server) {
            if (std::optional<std::string> line = flagHoldScoreWarning(config))
                warn(warnings, std::move(*line));
        }
    }
    return config;
}

bool isProtectedConfigName(std::string_view name) { return name == k_protected_config_name; }

bool isReadOnlyConfigFile(std::string_view name, ConfigSection domain) {
    return isProtectedConfigName(name) ||
           (name == k_tutorial_loadouts_name && domain == ConfigSection::k_loadouts);
}

bool domainDiffers(ConfigSection domain, GameConfig const& a, GameConfig const& b) {
    return serializeGameConfigDomain(domain, a) != serializeGameConfigDomain(domain, b);
}

std::string withConfigKeyValue(std::string const& text, std::string_view key,
                               std::string_view value) {
    std::string const replacement = std::string(key) + " = " + std::string(value);
    std::string result;
    bool replaced = false;
    std::istringstream stream(text);
    std::string line;
    while (std::getline(stream, line)) {
        std::string const stripped = trim(line);
        std::size_t const eq = stripped.find('=');
        bool const matches = !stripped.empty() && stripped[0] != '#' && eq != std::string::npos &&
                             trim(stripped.substr(0, eq)) == key;
        if (!matches) {
            result += line + "\n";
        } else if (!replaced) {
            result += replacement + "\n";
            replaced = true;
        }
    }
    if (!replaced) result += replacement + "\n";
    return result;
}

bool writeConfigKey(std::string const& dir, std::string const& name, ConfigSection domain,
                    std::string_view key, std::string_view value) {
    if (!isValidConfigName(name) || isReadOnlyConfigFile(name, domain)) return false;
    std::optional<std::string> text = readConfigDomainFile(dir, name, domain);
    if (!text) text = readConfigDomainFile(dir, std::string(k_protected_config_name), domain);
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    std::ofstream out(dir + "/" + domainFileName(name, domain), std::ios::trunc);
    if (!out) return false;
    out << withConfigKeyValue(text.value_or(std::string()), key, value);
    return static_cast<bool>(out);
}

namespace {

/// \brief The value of the `type=` token of a HUD element line; empty when it has none.
std::string_view hudLineType(std::string_view line) {
    std::size_t pos = 0;
    while (pos < line.size()) {
        std::size_t const space = line.find(' ', pos);
        std::string_view const token = line.substr(
            pos, space == std::string_view::npos ? std::string_view::npos : space - pos);
        if (token.starts_with("type=")) return token.substr(5);
        if (space == std::string_view::npos) break;
        pos = space + 1;
    }
    return {};
}

}  // namespace

bool spectatorLayoutPredatesQueue(GameConfig const& config) {
    if (!config.spectator_element_14.empty()) return false;
    static GameConfig const k_defaults;
    std::array<std::string GameConfig::*, 13> const elements = {
        &GameConfig::spectator_element_1,  &GameConfig::spectator_element_2,
        &GameConfig::spectator_element_3,  &GameConfig::spectator_element_4,
        &GameConfig::spectator_element_5,  &GameConfig::spectator_element_6,
        &GameConfig::spectator_element_7,  &GameConfig::spectator_element_8,
        &GameConfig::spectator_element_9,  &GameConfig::spectator_element_10,
        &GameConfig::spectator_element_11, &GameConfig::spectator_element_12,
        &GameConfig::spectator_element_13};
    return std::ranges::all_of(elements, [&](std::string GameConfig::* element) {
        return hudLineType(config.*element) == hudLineType(k_defaults.*element);
    });
}

int migrateSpectatorQueueElement(std::string const& dir) {
    namespace fs = std::filesystem;
    std::error_code ec;
    std::string const marker_path = dir + "/" + std::string(k_spectator_queue_migration_file);
    if (!fs::is_directory(dir, ec) || fs::exists(marker_path, ec)) return 0;
    int migrated = 0;
    for (std::string const& name : discoverConfigNames(dir, ConfigSection::k_hud)) {
        std::optional<std::string> const text =
            readConfigDomainFile(dir, name, ConfigSection::k_hud);
        if (!text) continue;
        GameConfig const layout = parseGameConfigDomain(ConfigSection::k_hud, *text).config;
        if (!spectatorLayoutPredatesQueue(layout)) continue;
        // A direct write, not writeConfigKey: the seeded default.hud.cfg is read-only to the
        // player but is a schema-default copy that predates the queue just the same.
        std::ofstream out(dir + "/" + domainFileName(name, ConfigSection::k_hud), std::ios::trunc);
        out << withConfigKeyValue(*text, "spectator_element_14", GameConfig{}.spectator_element_14);
        if (out) ++migrated;
    }
    std::ofstream marker(marker_path, std::ios::trunc);
    marker << "# The spectator queue element was added to the hud files of this directory once.\n";
    return migrated;
}

bool hudLayoutPredatesMatchBanner(GameConfig const& config) {
    if (!config.hud_element_24.empty() || !config.hud_element_25.empty() ||
        !config.spectator_element_15.empty() || !config.spectator_element_16.empty()) {
        return false;
    }
    static GameConfig const k_defaults;
    std::array<std::string GameConfig::*, 37> const elements = {
        &GameConfig::hud_element_1,        &GameConfig::hud_element_2,
        &GameConfig::hud_element_3,        &GameConfig::hud_element_4,
        &GameConfig::hud_element_5,        &GameConfig::hud_element_6,
        &GameConfig::hud_element_7,        &GameConfig::hud_element_8,
        &GameConfig::hud_element_9,        &GameConfig::hud_element_10,
        &GameConfig::hud_element_11,       &GameConfig::hud_element_12,
        &GameConfig::hud_element_13,       &GameConfig::hud_element_14,
        &GameConfig::hud_element_15,       &GameConfig::hud_element_16,
        &GameConfig::hud_element_17,       &GameConfig::hud_element_18,
        &GameConfig::hud_element_19,       &GameConfig::hud_element_20,
        &GameConfig::hud_element_21,       &GameConfig::hud_element_22,
        &GameConfig::hud_element_23,       &GameConfig::spectator_element_1,
        &GameConfig::spectator_element_2,  &GameConfig::spectator_element_3,
        &GameConfig::spectator_element_4,  &GameConfig::spectator_element_5,
        &GameConfig::spectator_element_6,  &GameConfig::spectator_element_7,
        &GameConfig::spectator_element_8,  &GameConfig::spectator_element_9,
        &GameConfig::spectator_element_10, &GameConfig::spectator_element_11,
        &GameConfig::spectator_element_12, &GameConfig::spectator_element_13,
        &GameConfig::spectator_element_14};
    // Elements the default gained without a migration of their own: an older copy has them empty.
    std::array<std::string GameConfig::*, 4> const later_elements = {
        &GameConfig::hud_element_21, &GameConfig::hud_element_22, &GameConfig::hud_element_23,
        &GameConfig::spectator_element_14};
    return std::ranges::all_of(elements, [&](std::string GameConfig::* element) {
        if ((config.*element).empty() &&
            std::ranges::find(later_elements, element) != later_elements.end()) {
            return true;
        }
        return hudLineType(config.*element) == hudLineType(k_defaults.*element);
    });
}

int migrateMatchBannerElements(std::string const& dir) {
    namespace fs = std::filesystem;
    std::error_code ec;
    std::string const marker_path = dir + "/" + std::string(k_match_banner_migration_file);
    if (!fs::is_directory(dir, ec) || fs::exists(marker_path, ec)) return 0;
    GameConfig const defaults;
    int migrated = 0;
    for (std::string const& name : discoverConfigNames(dir, ConfigSection::k_hud)) {
        std::optional<std::string> const text =
            readConfigDomainFile(dir, name, ConfigSection::k_hud);
        if (!text) continue;
        GameConfig const layout = parseGameConfigDomain(ConfigSection::k_hud, *text).config;
        if (!hudLayoutPredatesMatchBanner(layout)) continue;
        std::string updated = withConfigKeyValue(*text, "hud_element_24", defaults.hud_element_24);
        updated = withConfigKeyValue(updated, "hud_element_25", defaults.hud_element_25);
        updated =
            withConfigKeyValue(updated, "spectator_element_15", defaults.spectator_element_15);
        updated =
            withConfigKeyValue(updated, "spectator_element_16", defaults.spectator_element_16);
        std::ofstream out(dir + "/" + domainFileName(name, ConfigSection::k_hud), std::ios::trunc);
        out << updated;
        if (out) ++migrated;
    }
    std::ofstream marker(marker_path, std::ios::trunc);
    marker << "# The round banner and match strip elements were added to the hud files of this "
              "directory once.\n";
    return migrated;
}

int ensureNamedConfigFiles(std::string const& dir, std::string const& name) {
    if (!isValidConfigName(name) || isProtectedConfigName(name)) return 0;
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    GameConfig source = loadGameConfigNamedSet(dir, std::string(k_protected_config_name));
    source.player_uid = generatePlayerUid();
    int written = 0;
    for (ConfigSection const domain : allConfigSections()) {
        if (isReadOnlyConfigFile(name, domain)) continue;
        std::string const path = dir + "/" + domainFileName(name, domain);
        if (std::filesystem::exists(path, ec)) continue;
        std::ofstream out(path, std::ios::trunc);
        if (!out) continue;
        out << serializeGameConfigDomain(domain, source);
        if (out) ++written;
    }
    return written;
}

}  // namespace unbound
